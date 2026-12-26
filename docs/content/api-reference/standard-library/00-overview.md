---
title: Standard library APIs
---
The standard library consists of optional modules that are imported explicitly, for example with `import fs from "std/fs"`. Each module provides one facility: files, paths, dates, networking, and so on.

The step-by-step treatment of each module is in the [standard library guide](/standard-library/00-overview); the pages below are lookup tables of import forms, names and signatures. A *namespace* in a signature such as `fs.readFileSync(...)` is the module binding name in the importing program.

[Module imports](./imports.md) lists the default and named exports available for each specifier.

| Facility | Page | Function |
| --- | --- | --- |
| Console | [console](./console.md) | Print messages, time how long things take, and read typed input. |
| Environment | [env](./env.md) | Read settings the operating system provides, and load `.env` files. |
| Process | [process](./process.md) | Command-line arguments, exit codes, running other programs, standard streams. |
| File system | [fs](./fs.md) | Read, write, copy and watch files and folders. |
| I/O readiness | [io](./io.md) | Await socket readiness, poll a native operation or adapt callbacks. |
| Path | [path](./path.md) | Join and tidy up file paths (pure text work — no files are touched). |
| Operating system | [os](./os.md) | Host information: name, memory, processor count. |
| Math | [math](./math.md) | Ready-made constants (`PI`, `E`) and calculator functions. |
| Date | [Date](./date.md) | Create and compare dates and times (always in UTC — see the page). |
| JSON | [json](./json.md) | Turn JSON text into values and back, with type checking. |
| Cryptography | [crypto](./crypto.md) | True random bytes, secure hashes and encryption. |
| Buffer / Blob / File (built-in) | [buffer](./buffer.md) | Raw bytes and text encodings: the building blocks under files and networks. |
| Collections | [collections](./collections.md) | `Map` and `Set`, plus caches, queues and other containers from `std/collections`. |
| Concurrency | [concurrency](./concurrency.md) | Workers, threads and shared resources: `Worker`/`Thread`/`parallel` plus `SharedResource` from `std/concurrency`. |
| Network | [network](./network.md) | Fetch web pages, run a web server, chat over WebSockets, raw sockets and DNS. |
| Typed arrays | [typed-arrays](./typed-arrays.md) | Fixed-size number lists and raw byte views (built in — no import needed). |
| Regular expressions | [regular-expressions](./regular-expressions.md) | Search text with patterns like "three digits, then a dash". |
| URL | [url](./url.md) | Split web addresses into pieces and work with query strings. |
| Text | [text](./text.md) | Turn text into UTF-8 bytes and back again. |
| Time | [time](./time.md) | Stopwatches for measuring how long things take. |
| Readline | [readline](./readline.md) | Read lines typed by the user, one at a time. |
| Hash | [hash](./hash.md) | Fast fingerprint checksums for cache keys and change detection. |
| URL extensions | [url-extensions](./url-extensions.md) | How web addresses are resolved and tidied up, in detail. |
