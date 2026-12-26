---
title: Language APIs
---
The language APIs are the built-in value types and global functions available in every CP3 program without an import: text (`String`), native numeric types, lists (`Array`), objects (`Object`), typed arrays, asynchronous values (`Promise`), `EventEmitter`, and the global functions. Threading (`parallel.*`, workers, `SharedResource`) is documented with `std/concurrency` in the [standard library reference](../standard-library/concurrency.md), not here.

The step-by-step treatment is in the [Language guide](/language/00-overview) and the [global builtins chapter](/language/15-global-built-ins); the pages below are lookup tables of exact spellings and return types. Imported modules are documented in the [standard library](../standard-library/00-overview.md) pages.

## Pages

| Page | Contents |
| --- | --- |
| [String](./string.md) | Working with text: finding, cutting, changing and joining pieces of words. |
| [Numeric values](./number.md) | Working with numbers: converting text to numbers safely, and formatting numbers back to text. |
| [Array](./array.md) | Growable arrays, including adding, removing, searching, sorting and transforming them. |
| [Object](./object.md) | Objects and their properties, including listing their fields, copying and merging them. |
| [Typed arrays](./typed-arrays.md) | Lists of numbers with a fixed size each, for working with raw bytes. |
| [Promise](./promise.md) | Asynchronous results, continuations and rejection handling. |
| [Collections and arrays](./collections.md) | Iterate over keys, values and entries from `std/collections`. |
| [EventEmitter](./event-emitter.md) | Register listeners, emit events and remove subscriptions. |
| [parallel.*](../standard-library/concurrency.md) | Synchronous range processing and reductions on a native thread pool. |
| [Global functions](./global-functions.md) | Global functions for timers, cloning, base64, and conversions. |
