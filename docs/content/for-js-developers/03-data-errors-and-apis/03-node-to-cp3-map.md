---
title: "Node APIs to std map"
---
Identify the CP3 module, then write the import. There is no `node:` prefix and no npm equivalent; the spelling is `std/...`.

| JS / Node | CP3 import |
| --- | --- |
| `console.log`, terminal input | `import console from "std/console"` - `console.input(prompt?)` for a line |
| `fs.readFile`, `readFileSync`, `writeFileSync`, streams | `import fs from "std/fs"` |
| `path.join`, `path.basename`, ... | `import path from "std/path"` |
| `process.argv`, `process.env.NAME` | `import process from "std/process"` - `process.argv` is a `string[]`; `process.env` is a `Map<string, string>`, so read with `process.env.get("NAME")` (`string \| undefined`) |
| `Math.*` | `import Math from "std/math"` - not a global |
| `JSON.parse` / `stringify` | `import JSON from "std/json"` - `parse` requires a type argument |
| `Map`, `Set` | `import { Map, Set } from "std/collections"` (also available as ambient constructors without the import) |
| `Buffer.from(...)`, `Buffer.alloc(...)` | builtin — no import (`Buffer` is always in reach) |
| `TextEncoder`, `TextDecoder` | `import { TextEncoder, TextDecoder } from "std/text"` - `new TextEncoder()` / `new TextDecoder()` |
| `URL`, `URLSearchParams` | `import { URL, URLSearchParams } from "std/url"` |
| `encodeURIComponent` / `decodeURIComponent` (and URI forms) | `import url from "std/url"` - then `url.encodeURIComponent(text)` |
| `fetch`, HTTP server, WebSocket | `import { fetch, createServer, WebSocket } from "std/network"` - server details in the next chapter |
| `os.cpus()` | `import os from "std/os"` |
| `crypto` hashing / random bytes | `import crypto from "std/crypto"` - for example `crypto.sha256(text)` |
| Hash helpers | `import hash from "std/hash"` |
| Line-by-line stdin | `import readline from "std/readline"` - then `readline.readLine()` / `readline.readLines()` |

Browser globals (`document`, `window`) do not exist: CP3 programs are native executables with no DOM. A DOM-dependent npm package needs a CP3 replacement, not a shim.

`Promise`, the timers, and `sleep` need no import (previous page). For exact signatures, use the [standard-library index](/standard-library/00-overview/) and fix `cp3 check` errors module by module.

**Next:** [Servers, packages, and organizing code](../04-servers-packages-and-organization/index.md).
