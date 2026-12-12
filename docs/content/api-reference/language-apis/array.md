---
title: Array
---
An array is an ordered sequence of values of a single element type, each at a numbered position starting from 0. The type is written `T[]` or `Array<T>`; the two spellings are equivalent. Arrays are growable and shrinkable.

The step-by-step treatment is in the [arrays guide](/language/04-values-and-objects/04-arrays/); this page is a lookup table. No import is required. In the tables, "changes the list" indicates that the receiver itself is modified; "makes a copy" indicates that a new array is returned and the receiver is unchanged.

## Making a list

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `[e1, e2, …]` | `const a: T[] = [e1, e2]` | The items, written out | `T[]` | Creates a list from the items written out. The item kind is inferred from the items given; an empty list usually needs a type written down: `const a: number[] = []`. |
| `Array<T>(n)` / `new Array<T>(n)` | `Array<T>(length: number): T[]` | How many empty slots to make | `T[]` | A list of `n` empty slots (each filled with that kind's "nothing yet" value: 0, `""`, `false`…). The element kind must come from somewhere: the `<>` type, a binding annotation, or an immediate `.fill(...)` chain. A bare `Array(3)`/`new Array(3)` with none of those is rejected (`CP3401`), and reference-shaped items must be filled in afterwards with `.fill(...)`. |
| `Array.of` | `Array.of(...items: T[]): T[]` | The items | `T[]` | Creates a list from the arguments given: `Array.of(1, 2, 3)`. |
| `Array.from` | `Array.from(array: T[]): T[]` / `Array.from(view: TypedArray): number[]` | An existing list, or a typed array (fixed-size number list) | `T[]` / `number[]` | Copies another list (or converts a typed array, whose items become plain numbers) into a fresh ordinary list. A single non-number argument is never a length here, and other kinds of collections (including strings and general iterables) are not accepted. |
| `Array.isArray` | `Array.isArray(value): boolean` | Anything | `boolean` | Answers yes if the value is an ordinary list. Typed arrays answer no. |

`readonly number[]` is accepted when writing a type; it changes nothing at run time.

## Positions and length

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `length` | `length: number` | — | `number` | How many items are in the list right now. |
| `a[i]` | read gives `T`; writing checks the value fits `T` | `i`: a position starting at 0; a negative position counts back from the end (D99) | `T` | Reads or replaces the item at that position. Positions are checked: a position still out of range after the D99 adjustment (reading or writing) throws a catchable `Error` naming the index and length, instead of handing you garbage. (Typed arrays behave differently — see [typed arrays](./typed-arrays.md).) |
| `at` | `at(index: number): T \| undefined` | A position; negative counts back from the end | `T \| undefined` | The item at that position, or `undefined` ("nothing there") when the position is outside the list. The gentle version of `a[i]`. |

Iteration: `for...of` visits every item in order. Spreading produces a new list: `[...a]`. Spreading works on sets and maps too — see [collections](./collections.md).

## Changing the list itself

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `push` | `push(...items: T[]): number` | One or more items to add | `number` | Puts the items at the end. Hands back the new length. |
| `unshift` | `unshift(...items: T[]): number` | One or more items to add | `number` | Puts the items at the front, pushing everything else along. Hands back the new length. |
| `pop` | `pop(): T \| undefined` | — | `T \| undefined` | Removes the last item and returns it. `undefined` if the list was empty. |
| `shift` | `shift(): T \| undefined` | — | `T \| undefined` | Takes the first item off the list. `undefined` if the list was empty. |
| `sort` | `sort(comparator?: (a: T, b: T) => boolean): T[]` | Optional "which comes first?" rule | `T[]` | Puts the list in order, in place. Numbers sort smallest-first and text sorts A–Z by default. Items that compare equal keep their original order. |
| `parallelSort` | `parallelSort(comparator?: (a: T, b: T) => boolean): T[]` | Optional ordering rule, same as `sort` | `T[]` | Sorts like `sort`, but big lists may use several threads at once to go faster. |
| `reverse` | `reverse(): T[]` | — | `T[]` | Flips the list around (last becomes first), in place. |
| `splice` | `splice(start: number, deleteCount: number, ...items: T[]): T[]` | Where to cut, how many to remove, and optional replacements | `T[]` | Snips out some items (and optionally slots new ones in) at one spot. Hands back the items it removed. |
| `copyWithin` | `copyWithin(target: number, start: number, end?: number): T[]` | Where to copy to, where to copy from, optional stop | `T[]` | Copies a slice of the list onto another position, in place. Safe even when the areas overlap. |
| `fill` | `fill(value: T, start?: number, end?: number): T[]` | The value to write, and optionally a range (negative positions count from the end) | `T[]` | Writes the same value into every slot in the range, in place. The length never changes; for object values every slot shares the same object. |
| `unique` | `unique(): T[]` | — | `T[]` | Removes neighbouring duplicates, in place. Sorting first removes duplicates globally, not only adjacent ones. |
| `shuffle` | `shuffle(): T[]` | — | `T[]` | Mixes the list up randomly, in place. Fine for games — never for keys, passwords or anything secret, because the randomness is predictable. |

A `const` list can still be changed this way: `const` prevents rebinding the name to a different list; it does not freeze the list contents. See [mutability](/language/01-variables-and-bindings/03-mutability).

## Making changed copies (original untouched)

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `slice` | `slice(start?: number, end?: number): T[]` | Optional start and end positions (end not included) | `T[]` | A copy of just that stretch of the list. |
| `concat` | `concat(...items: (T \| T[])[]): T[]` | Items or whole lists to stick on | `T[]` | A new list: this list's items followed by the arguments passed (lists are unpacked). |
| `toSorted` | `toSorted(comparator?: (a: T, b: T) => boolean): T[]` | Optional ordering rule, same as `sort` | `T[]` | A sorted copy; the original keeps its order. |
| `toReversed` | `toReversed(): T[]` | — | `T[]` | A backwards copy; the original is untouched. |
| `toSpliced` | `toSpliced(start: number, deleteCount: number, ...items: T[]): T[]` | Same as `splice` | `T[]` | Like `splice`, but on a copy — the original stays as it was. |
| `with` | `with(index: number, value: T): T[]` | A position (negative counts from the end) and its new value | `T[]` | A copy with just that one position replaced. An out-of-range index returns the copy unchanged — unlike JavaScript, it does not throw. |
| `flat` | `flat(depth?: number): T[]` | How many nesting levels to flatten (default 1) | `T[]` | A copy with lists-inside-lists merged in, that many levels deep: `[[1, 2], [3]].flat()` gives `[1, 2, 3]`. |

## Asking every item a question

Each of these takes a small function — a "callback" — that answers something about one item. The callback may use just the item, or also its position and the whole list. It can be an inline arrow like `(x) => x > 0` or a named function.

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `map` | `map<U>(callback: (element: T, index: number, array: T[]) => U): U[]` | A function turning each item into something new | `U[]` | A new list with the function applied to every item, in order. |
| `flatMap` | `flatMap<U>(callback: (element: T, index: number, array: T[]) => U[]): U[]` | A function turning each item into a list | `U[]` | Like `map`, then flattens the resulting lists into one. The function must hand back a list each time. |
| `filter` | `filter(predicate: (element: T, index: number, array: T[]) => boolean): T[]` | A yes/no test per item | `T[]` | A new list keeping only the items that pass the test. |
| `forEach` | `forEach(callback: (element: T, index: number, array: T[]) => void): void` | A function to run per item | `void` | Runs the callback once per item, in order, and discards the results. Use it when the function *does* something rather than producing a value. |
| `reduce` | `reduce<U>(combine: (accumulator: U, element: T, index: number, array: T[]) => U, initial?: U): U` | A combining function, and optionally a starting value | `U` | Folds the whole list into one value (a total, a joined text, …). Without a starting value it begins with the first item — and an empty list is then a hard error, so pass an initial value when the list may be empty. |
| `reduceRight` | `reduceRight<U>(combine: (accumulator: U, element: T, index: number, array: T[]) => U, initial?: U): U` | Same as `reduce` | `U` | Like `reduce`, but folds from the last item to the first (without an initial value, the last item seeds the fold, and an empty list is a hard error). |
| `join` | `join(separator?: string): string` | Optional separator text (default a comma) | `string` | Glues all items into one text with the separator between them: `[1, 2, 3].join("-")` gives `"1-2-3"`. |
| `toString` | `toString(): string` | — | `string` | Exactly `join(",")`: the items joined into one text with commas. |

## Finding things

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `includes` | `includes(value: T, fromIndex?: number): boolean` | The value to look for, optional starting position (negative counts from the end) | `boolean` | Yes if that exact value is in the list at or after the starting position. Number equality is SameValueZero (`NaN` finds `NaN`, `+0`/`-0` count as equal). |
| `indexOf` | `indexOf(value: T, fromIndex?: number): number` | The value to look for, optional starting position (negative counts from the end) | `number` | Position of the first match at or after the starting position, or `-1` ("not there"). |
| `lastIndexOf` | `lastIndexOf(value: T, fromIndex?: number): number` | The value to look for, optional starting position (negative counts from the end) | `number` | Position of the last match at or before the starting position, or `-1`. |
| `find` | `find(predicate: (element: T, index: number, array: T[]) => boolean): T \| undefined` | A yes/no test per item | `T \| undefined` | The first item that passes the test, or `undefined` if none does. |
| `findIndex` | `findIndex(predicate: (element: T, index: number, array: T[]) => boolean): number` | A yes/no test per item | `number` | Position of the first passing item, or `-1`. |
| `findLast` | `findLast(predicate: (element: T, index: number, array: T[]) => boolean): T \| undefined` | A yes/no test per item | `T \| undefined` | The last item that passes the test, or `undefined`. |
| `findLastIndex` | `findLastIndex(predicate: (element: T, index: number, array: T[]) => boolean): number` | A yes/no test per item | `number` | Position of the last passing item, or `-1`. |
| `some` | `some(predicate: (element: T, index: number, array: T[]) => boolean): boolean` | A yes/no test per item | `boolean` | Yes if at least one item passes. |
| `every` | `every(predicate: (element: T, index: number, array: T[]) => boolean): boolean` | A yes/no test per item | `boolean` | Yes if every single item passes. |
| `binarySearch` | `binarySearch(target: T): number` | The value to look for | `number` | Position of the value in an **already sorted** list, or `-1`. Searching an unsorted list gives a meaningless answer — sort first, and sort the same way you search. |

## Listing contents, positions and pairs

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `keys` | `keys(): number[]` | — | `number[]` | A new list of the positions: `[0, 1, 2, …]`. |
| `values` | `values(): T[]` | — | `T[]` | A new list holding a copy of the items. |
| `entries` | `entries(): [number, T][]` | — | `[number, T][]` | A new list of `[position, item]` pairs. |

## Notes

- On an empty list, `pop`/`shift` and the `find` family give `undefined`. A position that exists always holds a real item, never `undefined` by accident.
- Writing `[1, , 3]` (a skipped slot) is allowed: the missing slot quietly holds the item type's "nothing yet" value (0 for numbers), so the list is always fully filled.
- Copying a list name (`const b = a`) does **not** copy the list — both names point at the same list, so changing one changes the other. Use `slice()` or `Array.from(a)` for a separate list. Copies are shallow: items inside (like nested lists) are still shared.
- For large lists of small whole numbers, `sort`/`parallelSort` with the default order may take a faster counting shortcut when the values fit a narrow range; the result is the same either way.

## Related pages

- [Arrays guide](/language/04-values-and-objects/04-arrays/)
- [Typed arrays](./typed-arrays.md) — fixed-size number lists
- [Collections](./collections.md) — `Map` and `Set`
