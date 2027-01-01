---
title: Scripts and hooks
---
Use a named script for a project operation such as generating assets. A hook runs automatically before or after a built-in command. Put both in `config/scripts.json`.

```json
{
  "scripts": { "generate": "echo generating assets" },
  "hooks": {
    "prebuild": "cp3c generate",
    "postbuild": "echo build succeeded"
  }
}
```

```sh
cp3c script
cp3c generate
cp3c script generate -- example
cp3c build
cp3c build --no-hooks
```

The first command lists scripts and hooks. The next two run the generator, with an extra argument in the second invocation. Use the explicit `script` form to pass arguments after `--`. Built-in command names are reserved. Commands run through the platform shell in the project root. Only run scripts from projects you trust.

## Control when hooks run

Use `pre` or `post` followed by `run`, `build`, `check`, `dev`, `fmt`, `clean`, `install`, `test` or `publish`. A failed pre-hook cancels the command. A post-hook runs only on success and can make the command fail. CP3 returns the failing script's exit code. The last example skips hooks for one build.

A nested compiler invocation inherits `CP3_SCRIPT_GUARD`, so the generator can invoke a compiler command without retriggering hooks. Scripts can call other scripts. The compiler stops at 16 nested scripts and reports a possible cycle. Opening an editor, running the language server, and installing a dependency do not execute that dependency's scripts.
