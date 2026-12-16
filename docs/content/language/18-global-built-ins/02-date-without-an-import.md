---
title: Date Without an Import
---
## What this lesson covers

`Date` is declared ambient — usable as a value (`new Date(0)`) and as an annotation name (`let d: Date`) with no import. Importing it explicitly also works and is how most projects spell it. The full date surface (getters/setters, formatting, parsing) lives in the standard library's [Date chapter](/standard-library/08-date); this page teaches only the import-free spelling.

```ts
import console from "std/console";

const d = new Date(0);
console.log(`${d.getTime()}`);
const later = Date.fromISOString("2024-01-15T12:30:00.000Z");
console.log(`${Date.parse("2024-01-15T12:30:00.000Z")}`);
```

Expected output:

```text
0
1705321800000
```

(`new Date(0)` is the epoch instant; `Date.parse` returns epoch milliseconds — an `i64` timestamp. Note `getTime` is called: `d.getTime()` runs the method.)

Importing explicitly also works and is how projects usually spell it: `import Date from "std/date";` declares the same construct as a module binding. See [Date](/standard-library/08-date) for the full surface.

## Recap

- `Date` works ambient (`new Date(0)`, `Date.parse`, `Date.fromISOString`) and via `"std/date"` — both spellings name the same construct.
- Depth — getters, setters, formatting, parsing — is in the standard library's [Date chapter](/standard-library/08-date).
