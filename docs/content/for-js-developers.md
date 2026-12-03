---
title: For JavaScript and TypeScript developers
chapter: Welcome
icon: Code2
---

CP3 builds native executables from TypeScript-shaped source. Use this guide to build a small program, learn the rules that affect JavaScript ports, and choose the right standard-library modules.

## Create and run a project

Install a [full CP3 distribution](./cli-and-compiler/05-native-toolchains.md), which includes the Clang toolchain. Then create a project:

```sh
cp3 init word-report --yes
cd word-report
cp3 run
```

Replace `src/index.cp3` with this program:

```ts
import console from "std/console";
import JSON from "std/json";

interface Report {
  name: string;
  scores: number[];
}

function ranked(report: Report): number[] {
  const scores = report.scores.slice();
  scores.sort((left, right) => left > right);
  return scores;
}

const report = JSON.parse<Report>('{"name":"Ada","scores":[8,13,5]}');
console.log(report.name);
console.log(ranked(report).join(", "));
```

```sh
cp3 check
cp3 run
cp3 build
```

The output is `Ada` followed by `13, 8, 5`. The scaffold's `package.json` selects the entry file and type system. `check` validates source and imports, `run` builds and starts it, and `build` produces the executable under `.cp3/out`. Use `cp3c` in place of `cp3` if that is the name on your PATH. See [Quick start](./quick-start.md) for project layout and [CLI commands](./cli-and-compiler/01-cli-commands.md) for options.

## Know which rules change

| If your JavaScript uses | Write this in CP3 |
| --- | --- |
| `if (count)` or `if (left - right)` | Write the boolean test explicitly, such as `if (count > 0)` or `if (left > right)`. |
| `values.sort((a, b) => a - b)` | Use `values.sort((a, b) => a < b)`. Both `sort` and `parallelSort` are stable and mutate the array. Use `toSorted` for a copy. |
| `JSON.parse(text)` | Use `JSON.parse<Model>(text)` with `std/json`. The parser checks the shape at runtime. |
| `any` or arbitrary object keys | Declare a shape, use a union where appropriate, or use `Map<string, Value>` from `std/collections` for dynamic keys. |
| `function f(): void` | Use `undefined` for an explicit no-result annotation. |
| `text.length` to count characters | Length measures UTF-8 bytes. Iterate with `for (const ch of text)` for code points. |
| `text[i]` to get a character | Use `text.charAt(i)` for a code point. Indexing returns a UTF-8 byte. |
| `require(...)` or Node globals | Use ES-style imports. For example, import `console` from `std/console`. |

A `const` binding can still reference a mutable array or object. Array assignment shares that object, so the example calls `slice()` before sorting. Use `parallelSort` for large arrays and a direct numeric or string comparison. Small arrays and general comparators use the serial path. See [arrays](./language/04-values-and-objects/04-arrays.md), [strings](./language/04-values-and-objects/05-strings.md), and [conditions and loops](./language/03-control-flow/01-conditions-and-loops.md).

## Choose a numeric mode

Start with the default `"typeSystem": "typescript"` if you are porting JavaScript. `number` is a 64-bit float and `boolean` is the logical type. Choose `"typeSystem": "native"` in `package.json` when you need fixed-width integers, distinct `f32` and `f64` values, or direct native imports. Native code uses `bool`. Use explicit conversions where widths differ. `cp3 init project --yes --type-system native` selects this mode at scaffolding time.

An imported CP3 package keeps its own type mode. When a native package returns an exact wide integer such as `i128` or `u64` to a TypeScript caller, the caller receives a [DecimalString](./language/07-native-types/05-decimal-string.md). Keep the value as text to preserve every digit or pass the text back to the native integer parameter. Use `parseInt(value, 10)` when a rounded `number` is acceptable. Out-of-range or malformed text fails at the package boundary. Direct `import native` belongs in a native-mode package. C++ `long long` maps to `i64` there.

See [project type settings](./language/07-native-types/01-project-type-system.md), [numeric rules](./language/07-native-types/03-numeric-rules.md), and [native interop](./cli-and-compiler/07-native-interop.md).

## Read data and handle errors

```ts
import console from "std/console";
import fs from "std/fs";
import JSON from "std/json";

interface Settings {
  service: string;
  enabled: boolean;
}

try {
  const text = await fs.readFile("settings.json");
  const settings = JSON.parse<Settings>(text);
  if (settings.enabled) {
    console.log(settings.service);
  }
} catch (error) {
  console.log("Could not load settings.json");
}
```

Put `{"service":"reporting","enabled":true}` in `settings.json` and run from the project directory. Use `fs.readFileSync` to load whole-file text at startup, or file streams for binary data and large files. The promise form `fs.readFile` currently does its whole-file read on the calling thread. Use a worker or the parallel APIs when work needs to run on another core. See [file I/O](./standard-library/04-fs.md), [JSON](./standard-library/09-json.md), [promises](./api-reference/language-apis/promise.md), and [async and non-blocking I/O](./internal-engineering/04-async-non-blocking-io.md).

## Find the standard-library equivalent

| JavaScript or Node API | CP3 import |
| --- | --- |
| Console and terminal input | `import console from "std/console"` |
| Files and paths | `import fs from "std/fs"`, `import path from "std/path"` |
| Process arguments and environment | `import process from "std/process"`, then `process.argv` or `process.env.get("NAME")` |
| JSON parsing and serialization | `import JSON from "std/json"` |
| Maps and sets | `import { Map, Set } from "std/collections"` |
| HTTP(S), routing, WebSockets | `import { fetch, createServer, WebSocket } from "std/network"` |
| Binary data | `import { Buffer } from "std/buffer"` |
| Text and URL helpers | `import { TextEncoder, TextDecoder } from "std/text"`, `import { URL, URLSearchParams } from "std/url"` |

`Promise`, `setTimeout`, `setInterval`, and the cancellation functions are built-ins. See the [standard-library index](./standard-library/00-overview.md) and [language API reference](./api-reference/00-overview.md) for signatures.

## Build an HTTP endpoint

```ts
import { compression, createServer } from "std/network";

const app = createServer();
app.use(compression());

app.get("/health", (req, res): undefined => {
  res.json({ status: "ok" });
});

app.listen(8080);
```

Run the server with `cp3 run` and open `http://localhost:8080/health`. Register middleware before the routes it needs to handle. The health response is below the default compression threshold. For larger responses, `compression()` negotiates Brotli, gzip, or deflate with the client. See [compression options](./standard-library/13-network.md#response-compression) and the [networking guide](./standard-library/13-network.md) for HTTPS and server threads.

## Organize code and dependencies

Put shared code in another `.cp3` file, export named symbols, and import them by relative path. Put stable interfaces on exported functions. For a reusable library, scaffold with `cp3 init my-library --yes --type package`, then use `cp3 publish` to produce a `.cp3pak`. Install it into the consuming project with `cp3 install path/to/my-library.cp3pak`. CP3 packages and native libraries have separate import paths. A Node package that depends on V8 or Node APIs needs a CP3 replacement or a native binding.

When a port fails, start with the first diagnostic from `cp3 check`. Use `cp3 run` to verify native linking and runtime behavior. Add tests for external input shapes, numeric limits, and error paths as you move each module across. See [modules](./language/06-modules-and-errors/01-modules.md), [packages](./cli-and-compiler/12-packages.md), and [diagnostics](./cli-and-compiler/06-diagnostics.md).
