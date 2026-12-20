---
title: "Arrays and pointers"
---

## Definition

An **array** contains a sequence of elements. A C pointer may refer to the first of those elements. The address alone carries no indication of the number of elements that follow it.

```c
int read_port(const int *port);
void job_count(int *out);
void adjust(int *values, size_t count);
int *samples(void);
```

```ts
const port: i32 = 3000;
const configured = sdk.read_port(port);
const count = sdk.job_count();
const levels: i32[] = [2, 5, 8];
sdk.adjust(levels);
const first = sdk.samples()[0];
```

In order, the four calls supply one value, receive one value, change a sequence, and read the first element of a sequence owned by the library. The last example assumes the library guarantees at least one element. Check the generated signature and the library's length rules before choosing an index.

## Contents of this section

1. [Single values and output parameters](./01-scalar-outputs.md) — Pass an input by address and receive one or several results.
2. [Numeric arrays and counts](./02-numeric-arrays.md) — Supply elements, respect fixed bounds and update a typed subarray.
3. [Views of native memory](./03-pointer-views.md) — Establish a length, check indexes and move through an array.
4. [Element types and nested pointers](./04-casts-and-nesting.md) — Interpret a documented address and follow a table of pointers.
