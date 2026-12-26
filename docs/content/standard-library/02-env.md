---
title: Environment variables
---
## Definition

Imagine your program is a person starting work on a new computer. Before it does anything, someone slips a notebook onto its desk. The notebook says things like:

- `APP_PORT = 8080` — "use port 8080"
- `APP_DEBUG = true` — "be chatty while debugging"
- `DATABASE_URL = postgres://...` — "here is where the database lives"

That notebook is the **environment**. Each entry is a **key** (the name, like `APP_PORT`) paired with a **value** (always text, like `"8080"`). A key–value pair like this is called an **environment variable**.

Why does this notebook exist? Because settings like ports and database addresses should *not* be typed directly into your program's code. The same program must run on your laptop, on a test server, and in production — with different settings each time, and no code changes. The environment is how the outside world whispers settings *into* the program.

The `.env` file is simply that notebook saved as a text file, so a project can carry its own starting settings around. One line per setting:

```text
APP_PORT=8080
APP_DEBUG=true
```

`std/env` is the small helper that reads this notebook for you: three functions, `get`, `has`, and `load`.

## Step 1: bring in the helper

```ts
import { env } from "std/env";
```

Notice the curly braces. `env` is a **named** import — you are requesting one named export, not the module default object (see the [overview](./00-overview.md) for the difference). The supported members are exactly `get`, `has`, and `load`. Any other name — say `env.set(...)` — is a compile-time error, not a quiet no-op.

## Step 2: check whether a setting exists — `env.has(key)`

**Why check first?** Because reading a missing setting throws (you will see that in a moment). Checking first lets *you* decide what "missing" should mean.

`env.has(key)` answers one yes/no question: *is this key present?*

```ts
if (!env.has("DATABASE_URL")) {
  throw new Error("DATABASE_URL must be configured");
}
```

1. `env.has("DATABASE_URL")` asks the notebook: "do you have this key?"
2. If the answer is no, `!` flips it to `true` (not false → true).
3. We throw a clear error naming the missing setting.

In other words: `has` is a doorbell. Ring it before you walk in.

### A subtle rule about empty values

Common pitfall: `has` has one non-obvious rule. The notebook is seeded from the operating system when your program first reads from it, and the seeding rule is:

- An operating-system variable that is **unset**, or present but **empty** (`KEY=` with nothing after the equals sign), counts as **absent** → `env.has` says `false`.
- A value written into the notebook *by your program* — through `env.load` (next section) or `process.env.set` — counts as **present** → `env.has` says `true`, even if you wrote an empty string.

```ts
// Suppose the OS has:  APP_HOST=    (empty, nothing after the =)
env.has("APP_HOST"); // false — empty OS values look absent

env.load(".env");    // suppose the file contains:  APP_HOST=
env.has("APP_HOST"); // true — the file wrote it into the notebook
```

Why this rule? Because "the setting says nothing" is usually meant as "no setting". But if your own code deliberately wrote an empty value (say, to *disable* a feature), the notebook respects that intention. The lesson: if you need "present **and** non-empty", check both — `has` alone only checks presence in the notebook.

## Step 3: read a value — `env.get<T>(key, options?)`

`get` reads one key and hands you the value. The `<T>` part needs explaining, because it is the one piece of this module that requires explanation.

### What `<T>` means

`<T>` is called a **type argument**. Read it as: *"and please, turn the text into a `T`."* The notebook stores only text, but you usually want a number or a boolean. So you tell `get` what shape you want:

```ts
const host = env.get<string>("APP_HOST");                    // text stays text
const port = env.get<f64>("APP_PORT", { default: 8080 }); // text becomes a f64
const debug = env.get<bool>("APP_DEBUG", { default: false });
```

Step by step for the second line:

1. Look up `APP_PORT` in the notebook.
2. Found `"8080"` (text). Convert it to a number: `8080`.
3. If `APP_PORT` is missing entirely, use the **default**: `8080`.

Rules worth memorizing:

- With no type argument and no default, the result is a **string**.
- When you give a `default`, its type is inferred if you omits `<T>` — you may write `env.get("APP_PORT", { default: 8080 })` and get a number back.
- Only three shapes are supported: `string`, `f64`, and `bool`. (`get` converts to exactly the representable primitives.)
- Boolean reading is forgiving: the texts `"false"`, `"0"`, and `""` read as `false`. **Anything else reads as `true`** — including `"yes"` and `"anything"`. Common pitfall: expecting `"no"` to be false. It is not. Only those three spellings are false.
- Number reading takes a leading numeric prefix the way the runtime's standard conversion does; text with no digits at all cannot convert, and that failure throws (see below).

### What happens when the key is missing

This is the most important behavior in the whole module, so here it is plainly:

- **No default given → `get` throws.** The error says the key is not set.
- **Default given → `get` returns the default.** No throw.
- **Key present but text cannot convert → `get` throws anyway**, even with a default. Why? Because silently falling back to the default would hide a real configuration mistake: someone *did* set the value, they just set it wrong. A loud error beats a quiet surprise.

```ts
// Throws: APP_PORT is not set, and no default was given.
const port = env.get<f64>("APP_PORT");

// Never throws for a missing key; returns 8080 instead.
const portOrDefault = env.get<f64>("APP_PORT", { default: 8080 });

// Present but unconvertible ("abc")? Still throws, default or not.
```

So the pattern for optional settings is: check with `has` first, or supply a default. The pattern for required settings is: call `get` with no default and let the throw tell you what is missing — at startup, where you can fix it.

## Step 4: load a `.env` file — `env.load(path)`

`load` reads a `.env`-style text file and copies its settings into your program's notebook. It throws if the file cannot be opened.

```ts
env.load(".env");
const endpoint = env.get<string>("SERVICE_URL");
```

The path is relative to your program's **working directory** (the folder your program was started from — the [process chapter](./03-process/) explains this in full) unless it is absolute. Think of the working directory as "the room the program woke up in".

### The file format, line by line

The parser understands the usual `.env` subset:

1. `KEY=VALUE` lines set a key.
2. Blank lines and lines starting with `#` are skipped (comments).
3. A leading `export ` is allowed and ignored: `export APP_PORT=8080` works like shell scripts write it.
4. Surrounding single or double quotes around the value are stripped: `APP_NAME="my app"` gives the value `my app`.
5. An unquoted value's trailing ` # comment` is dropped.
6. A line with no `=` at all is silently skipped.
7. A UTF-8 byte-order mark at the very start of the file is removed, so it cannot glue itself onto the first key's name.

### What `load` does *not* do

Two points to watch out for:

1. **`load` does not change the operating system.** It writes only into your program's in-memory notebook. Your shell never sees these values. Children you launch are a different story: they start from the `process.env` Map contents, so values loaded here *are* passed down by default — an `env` launch option can overlay or delete entries for a particular child (see [process](./03-process/)).
2. **`load` does not protect secrets.** It does not encrypt the file and will happily print a secret if you log the whole notebook. Never `console.log` everything you loaded. Keep real secret files out of source control.

## Step 5: the startup pattern — read once, validate once

Configuration should be read in **one place**, at the start of your program, before anything else uses it. Read once, validate once, then pass a plain typed object around. That way, "what is missing?" and "what failed to convert?" are answered in exactly one spot.

```ts
interface AppConfig {
  host: string;
  port: f64;
  verbose: bool;
}

function loadConfig(): AppConfig {
  return {
    host: env.get<string>("APP_HOST", { default: "127.0.0.1" }),
    port: env.get<f64>("APP_PORT", { default: 8080 }),
    verbose: env.get<bool>("APP_VERBOSE", { default: false }),
  };
}

const config = loadConfig();
console.log("bind", config.host, config.port, "verbose:", config.verbose);
```

Expected output (with nothing set in the environment):

```text
bind 127.0.0.1 8080 verbose: false
```

And if `APP_PORT=abc` is set, the same line throws `env: value of 'APP_PORT' is not a f64` — at startup, before your server binds anything. That is the point.

One honest limit: `get` performs no range or format validation. `8080` converts fine; so does `-5` and `99999`. If your app needs "ports between 1 and 65535", check that yourself right after reading — this boundary function is exactly where that check belongs.

## How it works underneath

`std/env` is a thin, honest layer over one shared notebook: the process family's environment map (`process.env`, a `Map<string, string>`). The map is seeded from the operating-system environment on first use — which is where the "empty OS value counts as absent" rule comes from. `env.load` parses its file line by line and writes each pair into that same map; it never calls the operating system's environment-setting functions. Children are launched starting from that same map's contents, so loaded values are passed down by default; only the operating system's own environment — your shell and already-running processes — is untouched.

`std/env` and `process.env` are related but not interchangeable. `process.env` is the raw map (use its `get`/`has`/`set` methods directly — see [process](./03-process/)). `std/env` adds typed conversion, defaults that throw-or-fallback, and file loading on top of it. Reach for `std/env` for reading configuration; reach for `process.env.set` only when you deliberately want to edit the notebook.

## Conversion details

For the curious: `get<T>` conversion is a small template — `string` passes through unchanged, `bool` is "false only for `""`, `"0"`, `"false`", everything else true", and `f64` runs the runtime's standard string-to-double conversion and throws `env: value of '<key>' is not a f64` when it finds no digits. Note it does **not** require the *whole* text to be numeric: the conversion consumes a numeric prefix. If you need strict whole-text validation, parse the string yourself with `std/json` number rules in mind or check the text before converting. Also beware the asymmetry: a **missing** key uses your default calmly, but a **present, unconvertible** key throws even with a default. That asymmetry is deliberate — it separates "not configured" (your policy decides) from "configured wrongly" (always an error).

## API summary

| Call | Returns | When the key is missing |
| --- | --- | --- |
| `env.get<string>(key)` | `string` | Throws (unless a default is given) |
| `env.get<f64>(key, { default })` | `f64` | Returns the default |
| `env.get<bool>(key, { default })` | `bool` | Returns the default |
| `env.has(key)` | `bool` | `false` (also `false` for empty OS values; `true` for values your program wrote, even empty ones) |
| `env.load(path)` | `undefined` | Throws if the file cannot be opened |

## Recap

1. The environment is a notebook of text settings your program reads at startup.
2. `has` asks "is it there?" — ring the doorbell before walking in.
3. `get<T>` reads and converts; missing + no default = throw; present-but-unconvertible = throw; missing + default = default.
4. Booleans: only `""`, `"0"`, `"false"` are false. Everything else is true.
5. `load` fills the notebook from a `.env` file — never the OS and never encrypted; children you launch start from this notebook's contents, so loaded values pass down by default.
6. Read configuration once, in one boundary function, and validate ranges yourself.

Next: [Process](./03-process/) — the program's own facts, and the notebook's home address.
