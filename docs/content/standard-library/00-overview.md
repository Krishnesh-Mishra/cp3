---
title: Standard library overview
---
This section documents the standard library as a sequence of chapters. Each module requires three items of knowledge before use:

1. **Where it lives** — the import statement.
2. **What it does** — the problem it solves, stated in plain terms.
3. **Common pitfalls** — the errors that occur most frequently in practice.

Each chapter follows the same order: definition of the concept, worked code, a short account of the underlying mechanism, further operating details, watch-outs, and a recap. All sections are part of the documentation and are presented without omission.

## What "standard library" means

A *library* is code someone else wrote that your program can reuse. It is the opposite of writing everything yourself every time.

A *standard* library means CP3 ships it with the compiler. It is imported directly; no separate installation step exists.

## How importing works

To use a tool, you first say where it lives. In CP3 that sentence is called an **import**. It looks like this:

```ts
import console from "std/console";
import math from "std/math";

console.log(math.sqrt(81));
```

Read it step by step:

1. `import console from "std/console";` — import the console module as `console`.
2. `import math from "std/math";` — import the math module as `math`.
3. `console.log(math.sqrt(81));` — "Use math to find the square root of 81, then print it. The answer is 9."

### Two import shapes

Most modules provide one **default** object containing the module members. That is the shape above: `console.log`, `math.sqrt`.

Some modules instead provide **named** exports, imported by name:

```ts
import { env } from "std/env";
import { Buffer } from "std/data";
```

In other words: a module is imported either as a whole, through its default object, or by named export.

### The collections special case

The collections family (`Map`, `Set`, `LRUCache`, `MultiMap`, `ConcurrentMap`, `Queue`, `Stack`, `PriorityQueue`, `RingBuffer`, `BitSet`) is available **without any import at all**, the same way TypeScript makes them ambient — always in reach. Writing `import { Map, Set } from "std/collections"` also works and changes nothing. See [Collections](/standard-library/12-collections/).

### Type-only imports

For annotation positions — places where you name a type but run no code — four modules offer a `/types` spelling that re-exports just the type names: `std/network/types`, `std/url/types`, `std/date/types`, and `std/text/types`. For example:

```ts
import { URL, URLSearchParams } from "std/url/types";
```

`Buffer` is imported directly from `std/data` for annotation positions as well as for values. There is deliberately no `std/collections/types`. Type-only imports run no runtime code, so they never pull in the module they describe.

### Common pitfalls

1. **Using a name without importing it.** `console.log(...)` only works after the import on the line above it. Confidence does not substitute for the import sentence.
2. **Importing the wrong shape.** If a module exports a named piece, a default import gives you nothing useful. Check the first code block of each chapter.
3. **Assuming unknown names "work like JavaScript".** They do not. The compiler recognizes the `std/*` specifiers in this section, and an unknown module or unknown member of a closed surface is a compile-time error. A familiar name is not a promise. See [Modules and imports](../language/06-modules-and-errors/01-modules.md).

## What is *not* a stdlib module

Strings and arrays are built into the language itself, not modules you import. Their chapters live with the language: [Built-in strings](../language/04-values-and-objects/05-strings/index.md) and [Built-in array methods](../language/04-values-and-objects/04-arrays/index.md). They are still part of your everyday toolkit — they simply do not need an import sentence.

## The module map

Read the chapters in this order. The order is the course order: basics first, bigger ideas later.

| Chapter | Module as you import it | What it gives you, in one sentence |
| --- | --- | --- |
| [Console](./01-console/) | `std/console` | Printing to the screen and reading one line or one key from the keyboard. |
| [Environment](./02-env.md) | `std/env` | Reading settings the operating system hands your program, and loading a `.env` file. |
| [Process](./03-process/) | `std/process` | Your program's own facts (arguments, id, working directory) and running other programs as children. |
| [File system](./04-fs/) | `std/fs` | Reading, writing, copying, and deleting files and folders on disk. |
| [Path](./05-path.md) | `std/path` | Building and taking apart file paths as pure text. |
| [Operating system](./06-os.md) | `std/os` | Facts about the machine: its name, home folder, CPUs, and memory. |
| [Math](./07-math.md) | `std/math` | Numbers: roots, rounding, angles, and `random()`. |
| [Date](./08-date/) | `std/date` | Points in time: today, deadlines, and calendar arithmetic. |
| [JSON](./09-json/) | `std/json` | Turning data into JSON text, and JSON text back into checked data. |
| [Cryptography](./10-crypto/) | `std/crypto` | Secure random bytes, strong hashes, and locked-box encryption. |
| [Buffer](/standard-library/11-buffer/) | `std/data` | Byte buffers and text encodings. Note the public name is `std/data`, even though the chapter slug is `11-buffer`. |
| [Collections](/standard-library/12-collections/) | `std/collections` | `Map`, `Set`, queues, stacks and other ready-made containers. |
| [Network](/standard-library/13-network/) | `std/network` | Fetch, web servers, TLS, WebSockets, and raw TCP/UDP sockets. |
| [Typed arrays](./16-typed-arrays.md) | — (built in) | Fixed-width numeric arrays living in raw bytes. No import needed. |
| [Regular expressions](./17-regular-expressions.md) | — (built in) | Patterns that search and split text. Written as `/pattern/flags`, no import needed. |
| [I/O readiness](./18-io.md) | `std/io` | Waiting until a socket is ready, for native libraries you bring yourself. |
| [URL and query strings](./19-url/) | `std/url` | Web addresses: taking them apart and building query strings. |
| [Text encoding](./20-text.md) | `std/text` | Turning text into UTF-8 bytes and back again. |
| [Time and stopwatches](./21-time.md) | `std/time` | Measuring *how long* things took, with a clock that never jumps. |
| [Readline](./22-readline.md) | `std/readline` | Reading lines from standard input, one at a time or all at once. |
| [Checksums](./23-hash.md) | `std/hash` | Fast fingerprints for detecting change — explicitly *not* security. |
| [URL extensions](./24-url-extensions.md) | `std/url` | The deeper URL rules: resolving relatives, tidying paths, form encoding. |

Notice the gaps in the numbering (there is no 14 or 15). That is history, not a missing lesson. The order of the chapters is what matters, not the numbers on them.

## Numbers: two "modes"

Most modules barely touch numbers. But when a module *does* hand you a number, you need to know one rule: the number's width depends on your project's **type mode**.

- In a `"typescript"` package, every such number is the familiar `number` type.
- In a `"native"` package, each value keeps its exact native width: ports are `u16`, process ids are `u32`, exit codes are `i32`, epoch-millisecond timestamps are `i64`, file sizes are `u64`, lengths and indices are `usize`, 32-bit checksums are `u32`, 64-bit checksums are `u64`, single bytes are `u8`, "-1 means not found" answers are `isize`, and code points are `u32`.

One exception: `std/math` is `f64` in native mode — every parameter and result — because floating-point math is its whole job. `std/json` follows its own `JSON.parse<T>` rules, taught in the [JSON chapter](./09-json/).

The full width table sits next to the `typeSystem` setting on the [project type system page](../language/07-native-types/01-project-type-system.md).

## Errors and waiting: the two failure shapes

Every failure in this library arrives in one of two shapes. Learning to spot which shape you are holding saves hours of confusion.

1. **A throw.** The call stops right there and raises an exception
   error you can catch with `try` and `catch`. Example: reading a
   missing environment value with no default.
2. **A rejected promise.** The call starts work that finishes later
   and returns a `Promise`. If the work fails, the promise *rejects*
   instead of throwing. You handle it with `await` inside a
   `try`/`catch`, or with `.catch(...)`.

In other words: synchronous calls throw; later-finishing calls reject. Each chapter names the shape for every function it teaches. Exceptions themselves are covered in [Errors and exceptions](../language/06-modules-and-errors/02-errors.md).

## Closed surfaces

Many modules here are *closed* namespaces. That is a technical word for a simple idea: the list of members is fixed, and the compiler knows the whole list.

Why does that matter? Because of mistakes like this:

```ts
import math from "std/math";

math.squareroot(81); // compile-time error: no such member
```

The compiler stops you immediately and suggests the real names (`sqrt`). A wrong name can never quietly become `undefined` at runtime. When a chapter says "closed surface", it simply means: *only the members listed in that chapter exist, and typos are caught before your program ever runs.*

## Recap

1. The standard library ships with CP3. Import a module before using its members.
2. Most modules import as one default object; a few import named pieces; collections need no import at all.
3. Strings and arrays are language builtins, not imports.
4. Numbers from modules follow your project's type mode — `number` in typescript mode, exact widths in native mode.
5. Failures come in two shapes: throws (now) and rejected promises (later).
6. Closed surfaces mean typos are compile-time errors, not runtime surprises.
