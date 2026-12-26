---
title: API reference
---
This section is a signature-level reference for the CP3 language and standard library. The [Language](/language/00-overview) and [Standard library](/standard-library/00-overview) sections provide the step-by-step treatment; this section provides compact lookup tables of names, signatures, parameters, return types and one-sentence descriptions.

Signatures use `T` for a type supplied or inferred at the call site. A question mark marks an optional parameter. `undefined` denotes completion without a result. A promise carries the type of its resolved value.

## The three areas

| Area | What is inside |
| --- | --- |
| [Language APIs](./language-apis/00-overview.md) | Things that are always available with no import: text (`String`), numeric values (`i32`, `u64`, `f64` and other native types), lists (`Array`), objects (`Object`), fixed-size number lists (typed arrays), `Promise`, `EventEmitter`, and everyday global functions. Threading (`parallel.*`, workers, `SharedResource`) is documented on the [standard-library concurrency page](./standard-library/concurrency.md). |
| [Standard library APIs](./standard-library/00-overview.md) | Modules imported with a statement such as `import fs from "std/fs"`: files, paths, math, dates, JSON, crypto, networking, and more — one page per module. |
| [Error codes](./error-codes/00-overview.md) | Every numbered diagnostic the compiler can print (for example `CP3401`). Each code has its own page stating what went wrong and how to correct it, with a minimal example. |

For a complete program, follow the [Quick start](/quick-start/).
