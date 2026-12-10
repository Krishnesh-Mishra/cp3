---
title: "Stringifying to a file"
---
```ts
JSON.stringifyToFileSync("./out.json", result);
await JSON.stringifyToFile("./out.json", result);
```

`stringifyToFileSync` / `stringifyToFile` serialize with the same rules as `stringify(value)` and then **overwrite** the destination file (raw write, no append); they take no type argument and throw on a write error.
