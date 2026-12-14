---
title: Exact integers and decimal text
---

An imported value keeps its declared type across package boundaries. A package can export an exact integer wider than the range of consecutive integers representable in `f64`.

```ts
export const eventId: u64 = 9007199254740993;
```

Convert explicitly when a protocol expects decimal text. Use `parseTo<string>(eventId)` to serialize the integer and `parseTo<u64>(text)` to check and recover it. The checked parser reports invalid syntax and values outside the target's range.
