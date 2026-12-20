---
title: Read a table of C strings
---

A function may return the address of several string pointers. Index the table to read one CP3 string at a time.

```c
const char *const *get_labels(void);
int check_labels(const char *const *items);
```

```ts
const labels = sdk.get_labels();
const first = labels[0];
const second = labels[1];
const status = sdk.check_labels(labels);
```

The example SDK guarantees two entries. Reading an entry copies the text into a CP3 string. Passing the table back to a compatible function uses the original table. If the SDK says the table expires at the next call, read the entries you need before making that call.

## Find the length

A pointer alone does not describe the number of entries. Use the count supplied by the library. When an API guarantees an exact count, `labels.asArray(count)` gives a bounded view. The count must be valid for this particular result.

Some tables end with a null pointer. A null string entry reads as empty text, which is also a valid label. When that distinction matters, use a count supplied by C. Avoid scanning an unknown table until a read happens to return an empty string.
