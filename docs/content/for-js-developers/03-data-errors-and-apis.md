---
title: "Data, errors, and finding APIs"
---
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

Put `{"service":"reporting","enabled":true}` in `settings.json` and run from the project directory. Use `fs.readFileSync` to load whole-file text at startup, or file streams for binary data and large files. The promise form `fs.readFile` currently does its whole-file read on the calling thread. Use a worker or the parallel APIs when work needs to run on another core. See [file I/O](../standard-library/04-fs.md), [JSON](../standard-library/09-json/index.md), [promises](../api-reference/language-apis/promise.md), and [async and non-blocking I/O](../internal-engineering/04-async-non-blocking-io.md).

## Find the standard-library equivalent

| JavaScript or Node API | CP3 import |
| --- | --- |
| Console and terminal input | `import console from "std/console"` |
| Files and paths | `import fs from "std/fs"`, `import path from "std/path"` |
| Process arguments and environment | `import process from "std/process"`, then `process.argv` or `process.env.get("NAME")` |
| JSON parsing and serialization | `import JSON from "std/json"` |
| Maps and sets | `import { Map, Set } from "std/collections"` |
| HTTP(S), routing, WebSockets | `import { fetch, createServer, WebSocket } from "std/network"` |
| Binary data | `import { Buffer } from "std/data"` |
| Text and URL helpers | `import { TextEncoder, TextDecoder } from "std/text"`, `import { URL, URLSearchParams } from "std/url"` |

`Promise`, `setTimeout`, `setInterval`, and the cancellation functions are built-ins. See the [standard-library index](../standard-library/00-overview.md) and [language API reference](../api-reference/00-overview.md) for signatures.
