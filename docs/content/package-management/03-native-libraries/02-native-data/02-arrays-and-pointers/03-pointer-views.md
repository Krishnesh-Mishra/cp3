---
title: "Views of native memory"
---

## Definition

A **view** gives access to storage that already exists. A write through a writable view changes that storage. The library still determines when the memory is valid.

```c
int *samples(void);
size_t sample_count(void);

/** @cp3 pointer_length */
const int *default_samples(size_t *count);
```

## When C returns the count

```ts
const defaults = sdk.default_samples();
console.log(defaults.length);
if (defaults.length > 0) console.log(defaults[0]);
```

`@cp3 pointer_length` tells the binding that the last parameter receives the number of elements. CP3 supplies it and returns a view with a known length. Indexes are checked against that length. The `const` declaration makes the elements read-only.

## When the address is the only result

```ts
const data = sdk.samples();
data[0] = 42;
```

The example assumes the SDK guarantees at least one writable integer. An index on a pointer of unknown length requires you to establish that it is valid. Accessing `data.length` is a compile-time error. Even a non-null pointer can have insufficient space for a requested index.

## When another call supplies the count

```ts
const view = data.asArray(sdk.sample_count());
if (view.length > 1) {
  const tail = view.offset(1);
  tail[0] = 50;
  console.log(view[1]); // 50
}
```

`asArray` supplies a bound without copying any elements. Give the number of elements valid at this address. An incorrect count can permit access outside the allocation. When a bound already exists, `asArray` can shorten it. Extending it past the available length fails.

`offset(1)` advances by one element. A bounded view checks the offset and reports the remaining length. A compatible pointer-and-count function can receive the bounded view directly. Finish using every view before an SDK operation releases or replaces the storage.

## Next step

[Element types and nested pointers](./04-casts-and-nesting.md) — Interpret a documented address and follow a table of pointers.
