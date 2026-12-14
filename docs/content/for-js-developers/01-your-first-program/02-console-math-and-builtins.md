---
title: "Console, Math, and builtins"
---
In Node, `console`, `Math`, and `JSON` are available without an import. In CP3, the three require an import; the timers and `Promise` do not.

| JS / Node | CP3 | Why |
| --- | --- | --- |
| global `console.log(...)` | `import console from "std/console";` then `console.log(...)` | `console` is a module, not a language global |
| global `Math.random()`, `Math.floor(x)` | `import Math from "std/math";` | Same `Math` name, explicit import |
| global `JSON.parse` / `JSON.stringify` | `import JSON from "std/json";` | Same spelling, explicit import; typed parse in chapter 3 |
| `Promise`, `.then`, `.catch` | No import | Built into the language |
| `setTimeout`, `setInterval`, `clearTimeout`, `clearInterval`, `sleep` | No import | Built into the language (event-loop timers) |

Use of an unimported `Math`, `JSON`, or `console` fails with a diagnostic that suggests the import line. Add the import.

## Reading a line of input

```ts
import console from "std/console";
import Math from "std/math";

console.log(Math.floor(2.7)); // 2
const line = await console.input("Name? ");
console.log(`Hello, ${line}`);
```

- `console.input(prompt?)` returns a `Promise<string>` - one line, terminator removed.
- At end of input (EOF) it resolves with `""`, so check for the empty string before parsing the line as a number.
- `console.log` accepts several arguments and joins them; template literals have the same behavior as in TS.

**Recap:** import `console`, `Math`, and `JSON`; timers and `Promise` need no import. Parse numeric text with checked `parseTo<T>(text)`. **Next:** [Rules that change](../02-rules-that-change/index.md).
