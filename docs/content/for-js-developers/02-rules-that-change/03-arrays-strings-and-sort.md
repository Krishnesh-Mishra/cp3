---
title: "Arrays, strings, and sort"
---
## Sorting: the comparator returns a boolean

| JS | CP3 | Why |
| --- | --- | --- |
| `a.sort((x, y) => x - y)` | `a.sort((x, y) => x < y)` | The comparator type is `(a, b) => boolean` |
| `a.sort((x, y) => y - x)` | `a.sort((x, y) => x > y)` | Same rule, descending |
| `const b = [...a].sort(...)` | `a.toSorted(...)`, or copy first: `a.slice().sort(...)` | `sort` mutates in place; `toSorted` returns a new array |

`sort`, `toSorted`, and `parallelSort` are stable. `parallelSort` is the large-array variant with the same comparator shape.

## Strings: bytes vs characters

CP3 strings are UTF-8 text. Two JS conventions differ:

| JS | CP3 | Why |
| --- | --- | --- |
| `text.length` counts characters | `text.length` counts UTF-8 **bytes** | `"é".length` is `2` in CP3 (one character, two bytes) |
| `text[i]` gets a character | `text[i]` gets one **byte**; use `text.charAt(i)` | `charAt(i)` returns the code point at position `i` |
| Count characters by looping indices | `for (const ch of text)` | Iterates code points in order |

```ts
import console from "std/console";

let a = [3, 1, 2];
a.sort((x, y) => x < y);
console.log(a.join(","));                 // 1,2,3 - original mutated
console.log(a.toSorted((x, y) => x > y).join(",")); // 3,2,1 - copy, sorted down
console.log("é".length);                   // 2 - bytes, not characters
console.log("héllo".charAt(1));            // é
```

**Recap:** boolean comparators, `sort` mutates (`toSorted`/`slice` copy), string `length` is bytes. **Next:** [Functions, classes, and this](./04-functions-classes-and-this.md).
