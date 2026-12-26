---
title: Environment
---
Configuration that must not be embedded in source code — a credential, a server address, a mode switch — is conventionally supplied through the *environment*: operating-system name-and-text pairs passed to the process. `std/env` reads those pairs (always as text), converts them on request, and loads them from a `.env` file (a text file of `NAME=value` lines).

Import it as a named import; the binding name is `env`:

```ts
import { env } from "std/env";
```

This module is distinct from the `process.env` map (see [Process](./process.md)); the two lookups are related but separate. `env.get<T>` converts text to the requested type; it does not validate ranges or formats, which remain the caller's responsibility. Only `string`, `f64` and `bool` are supported as `T` (`bool` reads `"false"`, `"0"` and `""` as false and everything else as true). The supported members are exactly `get`, `has` and `load`; any other member is a compile-time diagnostic. The full treatment is in the [env guide](/standard-library/02-env); this page is a lookup table.

## Members

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `env.get` | `env.get<T>(key: string): T` | The setting's name | `T` | Reads a setting as the type named in `<>` (text when `<>` is omitted). Throws if the setting is missing and no default was given. |
| `env.get` (with default) | `env.get<T>(key: string, options: { default: T }): T` | The name, and a fallback object | `T` | Reads the setting, or hands back `options.default` when it is missing. When `<T>` is omitted, the type is inferred from the default value. |
| `env.has` | `env.has(key: string): bool` | The setting's name | `bool` | Yes if the setting is present (see the empty-value rule below). |
| `env.load` | `env.load(path: string): undefined` | A file path (relative to the working directory unless absolute) | `undefined` | Reads a `.env`-style file into this process's settings (`process.env`), so later `env.get`/`has` can see them. Throws if the file cannot be opened. Does not touch the parent shell or the file itself. Children you launch start from the `process.env` Map contents, so values loaded here pass down by default (an `env` launch option can overlay or delete entries). |

## When a setting is missing or empty

| Call | What happens |
| --- | --- |
| `env.get<T>(key)` with no default | Throws when the setting is absent. |
| `env.get<T>(key, { default })` | Returns the default instead. |
| `env.get<T>(key, { default })` with the key present but its text not convertible to `T` | Throws anyway — a default covers a missing key only, never a present-but-unconvertible value. |
| `env.has(key)` | Answers `false` when the key is missing — and also when the operating system supplied it empty (`KEY=` with nothing after the `=`). Values written in by `env.load` (or `process.env.set`) count as present even when empty. |
| `env.load(path)` | Throws if the file cannot be read. |

In short: an empty operating-system value looks "absent" to `has`, while anything this process wrote counts as present. Requiring a non-empty value requires checking the contents as well as presence.

Behavior details: [env guide](/standard-library/02-env)
