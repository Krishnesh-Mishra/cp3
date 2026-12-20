---
title: "Tables of strings"
---

## Passing a list

A **string table** holds one pointer for each string. In `const char *const *`, both the characters and the entries are read-only through this parameter. For a list of input names, supply a CP3 array of strings.

```c
int set_names(const char *const *names, size_t count);
```

```ts
const names: string[] = ["red", "blue"];
const status: i32 = sdk.set_names(names, names.length);
```

The count is two, regardless of how many characters each name contains. Supply the count when the binding lists it separately. The function must finish reading the table and its strings before returning. If the SDK keeps any of the addresses, arrange for it to copy the strings into storage that lasts long enough.

## Receiving a list

A function may return the address of several string pointers. Index the table to read one CP3 string at a time.

```c
const char *const *get_labels(void);
int check_labels(const char *const *items);
```

```ts
const labels = sdk.get_labels();
const first = labels[0];
const second = labels[1];
const checked = sdk.check_labels(labels);
```

The example SDK guarantees two entries. Reading an entry copies the text into a CP3 string. Passing the table back to a compatible function uses the original table. If the SDK says the table expires at the next call, read the entries you need before making that call.

## Find the length

A pointer alone does not describe the number of entries. Use the count supplied by the library. When an API guarantees an exact count, `labels.asArray(count)` gives a bounded view. The count must be valid for this particular result.

Some tables end with a null pointer. A null string entry reads as empty text, which is also a valid label. When that distinction matters, use a count supplied by C. Avoid scanning an unknown table until a read happens to return an empty string.

## A table declared with brackets

A declaration such as `const char *const names[2]` requires at least two names. Supply the same `string[]` form. A table of handles such as `Thing *const things[]` accepts an array of the corresponding handles. Each address refers to a separate string or object. See [arrays of records](../03-structs-and-unions/04-record-arrays.md) for the form that carries the records themselves.

## Next step

[Reading and writing buffers](./03-buffers.md) — Choose a capacity, limit a call to a slice and use the byte count.
