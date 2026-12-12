// The default project vocabulary is TypeScript. Each sample is a standalone main.cp3.
export const examples = [
  {
    group: 'Web & data',
    items: [
      {
        name: 'json', title: 'Parse typed JSON',
        description: 'Parse with simdjson and check the result against your interface in one call.',
        code: `import JSON from "std/json";
import console from "std/console";

interface User {
  name: string;
}

const text = '{"name":"Ada"}';
const user = JSON.parse<User>(text);
console.log(user.name); // Ada`,
      },
      {
        name: 'network', title: 'Serve an API',
        description: 'Return a JSON response from a native HTTP server.',
        code: `import { createServer } from "std/network";
import console from "std/console";

const app = createServer();
app.get("/hello", (req, res) => {
  res.json({ message: "Hello!" });
});

app.listen(3000, () => {
  console.log("Listening on port 3000");
});`,
      },
      {
        name: 'url', title: 'Read a query string',
        description: 'Extract a search term without splitting or decoding strings by hand.',
        code: `import { URL } from "std/url";
import console from "std/console";

const page = new URL("https://example.com/?q=cp3");
const term = page.searchParams.get("q");
console.log(term); // cp3`,
      },
      {
        name: 'crypto', title: 'Compute a digest',
        description: 'Get a SHA-256 fingerprint for a message or a buffer of bytes.',
        code: `import crypto from "std/crypto";
import console from "std/console";

const digest = crypto.sha256("Hello, CP3!");
console.log(digest);`,
      },
      {
        name: 'buffer', title: 'Encode bytes',
        description: 'Encode text as hex. CP3 v0.3.1 uses std/buffer. Newer sources use std/data.',
        code: `import { Buffer } from "std/buffer";
import console from "std/console";

const bytes = Buffer.from("CP3");
console.log(bytes.toString("hex")); // 435033`,
      },
      {
        name: 'text', title: 'Decode UTF-8',
        description: 'Convert between text and the bytes sent over the wire.',
        code: `import { TextEncoder, TextDecoder } from "std/text";
import console from "std/console";

const encoder = new TextEncoder();
const decoder = new TextDecoder();
const bytes = encoder.encode("Hello!");
console.log(decoder.decode(bytes)); // Hello!`,
      },
    ],
  },
  {
    group: 'System',
    items: [
      {
        name: 'fs', title: 'Read a file',
        description: 'Check for a project manifest before reading its contents.',
        code: `import fs from "std/fs";
import console from "std/console";

const file = "package.json";
if (fs.existsSync(file)) {
  console.log(fs.readFileSync(file));
}`,
      },
      {
        name: 'path', title: 'Build a path',
        description: 'Join path segments using the right separator for your platform.',
        code: `import path from "std/path";
import console from "std/console";

const entry = path.join("src", "index.cp3");
console.log(entry);`,
      },
      {
        name: 'env', title: 'Load settings',
        description: 'Read a typed environment variable with a fallback value.',
        code: `import { env } from "std/env";
import console from "std/console";

const port = env.get<number>("PORT", {
  default: 3000
});
console.log(port);`,
      },
      {
        name: 'os', title: 'Count processors',
        description: 'Find out how many logical processors are available to your app.',
        code: `import os from "std/os";
import console from "std/console";

console.log(os.platform());
console.log("Logical CPUs:", os.cpus());`,
      },
      {
        name: 'process', title: 'Read arguments',
        description: 'Pick up a name passed to a command-line program.',
        code: `import process from "std/process";
import console from "std/console";

const args = process.argv;
const name = args.length > 1 ? args[1] : "world";
console.log("Hello,", name);`,
      },
      {
        name: 'readline', title: 'Prompt for input',
        description: 'Wait for a line of input asynchronously.',
        code: `import readline from "std/readline";
import console from "std/console";

async function greet() {
  console.log("Your name?");
  const name = await readline.readLine();
  console.log("Hello,", name);
}

greet();`,
      },
    ],
  },
  {
    group: 'Utilities',
    items: [
      {
        name: 'collections', title: 'Store key-value pairs',
        description: 'Track scores with a typed map.',
        code: `import { Map } from "std/collections";
import console from "std/console";

const scores = new Map<string, number>();
scores.set("Ada", 42);
console.log(scores.get("Ada")); // 42`,
      },
      {
        name: 'math', title: 'Calculate distance',
        description: 'Find the distance between two points with basic arithmetic and a square root.',
        code: `import Math from "std/math";
import console from "std/console";

const dx = 3;
const dy = 4;
const distance = Math.sqrt(dx * dx + dy * dy);
console.log(distance); // 5`,
      },
      {
        name: 'date', title: 'Format a timestamp',
        description: 'Format the current UTC time for a log or API response.',
        code: `import Date from "std/date";
import console from "std/console";

const now = Date.now();
console.log(now.toISOString());`,
      },
      {
        name: 'time', title: 'Measure elapsed time',
        description: 'Use a monotonic stopwatch to measure work in milliseconds.',
        code: `import time from "std/time";
import console from "std/console";

const watch = time.stopwatch();
watch.start();
let sum = 0;
for (let i = 0; i < 10000; i++) sum += i;
watch.stop();
console.log(sum, watch.elapsed(), "ms");`,
      },
      {
        name: 'hash', title: 'Compare checksums',
        description: 'Check whether two small changes produce the same CRC32 checksum.',
        code: `import hash from "std/hash";
import console from "std/console";

const before = hash.crc32("v1");
const after = hash.crc32("v2");
console.log(before === after); // false`,
      },
      {
        name: 'console', title: 'Print a message',
        description: 'Print a greeting using a familiar console call.',
        code: `import console from "std/console";

const name = "Ada";
console.log("Welcome,", name); // Welcome, Ada`,
      },
    ],
  },
] as const;
