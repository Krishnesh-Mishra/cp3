---
title: Language APIs
---
The language APIs are the built-in value types and global functions available in every CP3 program without an import: text (`String`), numbers (`Number`), lists (`Array`), objects (`Object`), typed arrays, asynchronous values (`Promise`), lookup tables (`Map`, `Set`), `EventEmitter`, and the global functions. Threading (`parallel.*`, workers, `SharedResource`) is documented with `std/concurrency` in the [standard library reference](../standard-library/concurrency.md), not here.

The step-by-step treatment is in the [Language guide](/language/00-overview) and the [global builtins chapter](/language/15-global-built-ins); the pages below are lookup tables of exact spellings and return types. Imported modules are documented in the [standard library](../standard-library/00-overview.md) pages.

## Pages

| Page | Contents |
| --- | --- |
| [String](./string.md) | Working with text: finding, cutting, changing and joining pieces of words. |
| [Number](./number.md) | Working with numbers: converting text to numbers safely, and formatting numbers back to text. |
| [Array](./array.md) | Lists of things: adding, removing, searching, sorting and transforming them. |
| [Object](./object.md) | Named boxes of data: listing their fields, copying and merging them. |
| [Typed arrays](./typed-arrays.md) | Lists of numbers with a fixed size each, for working with raw bytes. |
| [Promise](./promise.md) | "I will finish later" values: waiting for results without freezing the program. |
| [Collections](./collections.md) | Lookup tables (`Map`), no-duplicates sets (`Set`), and the extended family (`LRUCache`, `Queue`, `Stack`, `PriorityQueue`, `RingBuffer`, `BitSet`, `MultiMap`, `ConcurrentMap`). |
| [EventEmitter](./event-emitter.md) | A notice board: when something happens, everyone who signed up hears about it. |
| [parallel.*](../standard-library/concurrency.md) | Moved to `std/concurrency`: splitting heavy number work across pool threads (the old page here is a pointer). |
| [Global functions](./global-functions.md) | Handy functions that are always in reach: timers, cloning, base64, and conversions. |
