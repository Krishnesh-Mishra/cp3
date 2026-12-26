---
title: Standard library overview
---
The CP3 standard library ships with the compiler. Import modules by their `std/` specifiers. Each module declares the operations and types it provides.

## Default and named imports

```ts
import console from "std/console";
import Math from "std/math";

console.log(Math.sqrt(81));
```

The first import binds the output module to `console`. The second provides `Math.sqrt`. The program prints `9`.

### Import forms

Most modules provide one **default** object containing the module members. That is the shape above: `console.log`, `Math.sqrt`.

Some modules instead provide **named** exports, imported by name:

```ts
import { env } from "std/env";
```

The available import forms depend on the module. See [Module imports](/api-reference/standard-library/imports) for the default and named exports.

### Collections and built-in values

Import the collection types used by the program from `std/collections`. The same module exposes maps, sets, queues, stacks, caches and other [collections](./12-collections/).

```ts
import { Map, Set } from "std/collections";

const names = new Map<string, string>();
const active = new Set<string>();
```

`Buffer`, `Blob` and `File` are built into the language. See [Buffer, Blob, and File](/language/14-buffers-and-binary-data/).

### Type-only imports

For annotation positions — places where you name a type but run no code — four modules offer a `/types` spelling that re-exports just the type names: `std/network/types`, `std/url/types`, `std/date/types`, and `std/text/types`. For example:

```ts
import { URL, URLSearchParams } from "std/url/types";
```

Use `Buffer`, `Blob` and `File` directly in type annotations. Type-only imports do not load runtime code.

### Check an import

1. If the compiler cannot find a name, check that the file using it contains the import.
2. For a missing export, compare the default or named import with the module's declaration.
3. For a missing module, check its specifier and the dependencies of the importing package. See [Modules and imports](/language/12-modules-and-imports/01-importing-and-exporting-modules).

## What is *not* a stdlib module

Strings and arrays are built into the language itself, not modules you import. Their chapters live with the language: [Built-in strings](/language/05-values-and-objects/strings) and [Built-in array methods](/language/05-values-and-objects/arrays). The same is true of `Buffer`, `Blob`, and `File` — language builtins with no import, taught in the Language section's [Buffers, Blobs, and Files](/language/14-buffers-and-binary-data) chapter. They are still part of your everyday toolkit — they simply do not need an import sentence.

## The module map

Read the chapters in this order. The order is the course order: basics first, bigger ideas later.

| Chapter | Module as you import it | What it gives you, in one sentence |
| --- | --- | --- |
| [Console](./01-console/) | `std/console` | Printing to the screen and reading one line or one key from the keyboard. |
| [Environment](./02-env.md) | `std/env` | Reading settings the operating system hands your program, and loading a `.env` file. |
| [Process](./03-process/) | `std/process` | Your program's own facts (arguments, id, working directory) and running other programs as children. |
| [I/O readiness and completion](/api-reference/standard-library/io) | `std/io` | Wait for descriptor readiness, observe native progress or run a blocking call off the event loop. |
| [File system](./04-fs/) | `std/fs` | Reading, writing, copying, and deleting files and folders on disk. |
| [Path](./05-path.md) | `std/path` | Building and taking apart file paths as pure text. |
| [Operating system](./06-os.md) | `std/os` | Facts about the machine: its name, home folder, CPUs, and memory. |
| [Math](./07-math.md) | `std/math` | Numbers: roots, rounding, angles, and `random()`. |
| [Date](./08-date/) | `std/date` | Points in time: today, deadlines, and calendar arithmetic. |
| [JSON](./09-json/) | `std/json` | Turning data into JSON text, and JSON text back into checked data. |
| [Cryptography](./10-crypto/) | `std/crypto` | Secure random bytes, strong hashes, and locked-box encryption. |
| [Collections](/standard-library/12-collections/) | `std/collections` | `Map`, `Set`, queues, stacks and other ready-made containers. |
| [Network](/standard-library/13-network/) | `std/network` | Fetch, web servers, TLS, WebSockets, and raw TCP/UDP sockets. |
| [Typed arrays](./16-typed-arrays.md) | — (built in) | Fixed-width numeric arrays living in raw bytes. No import needed. |
| [Regular expressions](./17-regular-expressions.md) | — (built in) | Patterns that search and split text. Written as `/pattern/flags`, no import needed. |
| [URL and query strings](./19-url/) | `std/url` | Web addresses: taking them apart and building query strings. |
| [Text encoding](./20-text.md) | `std/text` | Turning text into UTF-8 bytes and back again. |
| [Time and stopwatches](./21-time.md) | `std/time` | Measuring *how long* things took, with a clock that never jumps. |
| [Readline](./22-readline.md) | `std/readline` | Reading lines from standard input, one at a time or all at once. |
| [Checksums](./23-hash.md) | `std/hash` | Fast fingerprints for detecting change — explicitly *not* security. |
| [URL extensions](./24-url-extensions.md) | `std/url` | The deeper URL rules: resolving relatives, tidying paths, form encoding. |
| [Concurrency](./25-concurrency/) | `std/concurrency` | Workers, threads, the `parallel.*` pool, and `SharedResource` handles for sharing one live object deliberately. |

Notice the gaps in the numbering (there is no 14 or 15). That is history, not a missing lesson. The order of the chapters is what matters, not the numbers on them.

## Numeric widths

Library signatures use the same native types in every project. Lengths and sizes use `usize`. Search results with a `-1` sentinel use `isize`. Ports and HTTP status codes use `u16`. Dates expose epoch timestamps as `i64`, and file sizes and 64-bit checksums use `u64`.

`std/math` uses `f64` for floating-point calculations. `JSON.parse<T>` parses exact integers when the target type declares an integer field. See the [width table](/language/04-numbers/02-native-fixed-width-types#standard-library-widths) and the [JSON chapter](./09-json/).

## Errors and waiting: the two failure shapes

Every failure in this library arrives in one of two shapes. Learning to spot which shape you are holding saves hours of confusion.

1. **A throw.** The call stops right there and raises an exception
   error you can catch with `try` and `catch`. Example: reading a
   missing environment value with no default.
2. **A rejected promise.** The call starts work that finishes later
   and returns a `Promise`. If the work fails, the promise *rejects*
   instead of throwing. You handle it with `await` inside a
   `try`/`catch`, or with `.catch(...)`.

In other words: synchronous calls throw; later-finishing calls reject. Each chapter names the shape for every function it teaches. Exceptions themselves are covered in [Throwing and Catching Errors](/language/11-error-handling/01-throwing-and-catching-errors).

## Closed surfaces

Many modules here are *closed* namespaces. That is a technical word for a simple idea: the list of members is fixed, and the compiler knows the whole list.

Why does that matter? Because of mistakes like this:

```ts
import Math from "std/math";

Math.squareroot(81); // compile-time error: no such member
```

The compiler stops you immediately and suggests the real names (`sqrt`). A wrong name can never quietly become `undefined` at runtime. When a chapter says "closed surface", it simply means: *only the members listed in that chapter exist, and typos are caught before your program ever runs.*

## Recap

1. The standard library ships with CP3. Import a module before using its members.
2. Use named imports for collections. `Buffer`, `Blob` and `File` are available directly.
3. Strings and arrays are language builtins, not imports.
4. Library signatures use fixed numeric widths.
5. Failures come in two shapes: throws (now) and rejected promises (later).
6. Closed surfaces mean typos are compile-time errors, not runtime surprises.
