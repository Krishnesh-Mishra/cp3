---
title: parallel
---
`parallel` has moved. It is no longer documented as a language builtin; together with workers and `SharedResource` it belongs to CP3's threading facilities under `std/concurrency`, and the canonical signature page is now [Concurrency](../standard-library/concurrency.md) (its `parallel.*` section carries the `parallel.for` / `parallel.reduce` / `parallel.run` signatures and the full safety contract). This page is kept as a pointer so existing links keep working.

Access facts, for readers landing here: the spellings work with no import, and an exact-name import (`import { parallel } from "std/concurrency"`) changes nothing — the compiler recognises the spellings by exact name, so aliased imports (`parallel as p`) are not recognised. The constructs themselves are unchanged: a synchronous native pool for CPU-bound work, closures that cannot be `async` and cannot write captured state.

## Related pages

- [Concurrency reference](../standard-library/concurrency.md) — canonical `parallel.*` signatures and safety contract, plus `Worker`/`Thread` and `SharedResource<T>`
- [Concurrency teaching chapter](/standard-library/25-concurrency/) — when to use the pool, when not to, and how it compares with workers and shared handles
- [Error codes](../error-codes/00-overview.md) — concurrency codes `CP3901`–`CP3913`
