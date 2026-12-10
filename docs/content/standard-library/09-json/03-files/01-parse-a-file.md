---
title: "Parsing a file"
---
```ts
const settings = JSON.parseFileSync<Settings>("./settings.json");
const settingsAsync = await JSON.parseFile<Settings>("./settings.json");
```

`parseFileSync` / `parseFile` read and parse exactly like `JSON.parse<T>` on the file's text — the same type-argument rules (inline objects, interfaces, primitives and primitive arrays), the same runtime shape validation, the same duplicate-key and missing/extra-key semantics. A missing or unreadable file, invalid JSON, or a shape mismatch all throw the same error class `JSON.parse<T>` uses (the `fs` read error is boxed into it as well). `parseFile` rejects the promise on the same class; await or try/catch it as usual.
