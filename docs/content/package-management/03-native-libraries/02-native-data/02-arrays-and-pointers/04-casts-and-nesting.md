---
title: "Element types and nested pointers"
---

## An address without an element type

A `void *` can identify memory of many different kinds. Use a cast only when the library tells you the actual element type, the number of elements and whether the caller can read or write them.

```c
void *get_address(void);
void update_values(int *values, size_t count);
```

```ts
const values = sdk.get_address().cast<i32>().asArray(4);
values[0] = 10;
sdk.update_values(values);
```

Here the SDK guarantees four writable, correctly aligned C integers. `cast<i32>()` selects the element type. The operation checks alignment and preserves any read-only restriction. `asArray(4)` supplies the count in units of the new element type.

A cast cannot establish that memory is accessible to the CPU. Use the library's transfer operations for [device memory](../04-handles/02-status-and-outputs.md).

## Following two pointers

```c
int **cells(void);
void swap_cells(int **cells);
```

```ts
const cells = sdk.cells().asArray(2);
console.log(cells[0][0], cells[1][0]);
sdk.swap_cells(cells);
console.log(cells[0][0], cells[1][0]);
```

The first index selects an address from the table. The second selects an integer at that address. This example assumes that each entry points to at least one integer. The bound of two applies only to the outer table. Obtain a separate length before treating an inner entry as a longer array.

## A table of numeric pointers

```c
float *first_row(void);
float *second_row(void);
void scale(float *const rows[2]);
```

```ts
const rows = [sdk.first_row(), sdk.second_row()];
sdk.scale(rows);
```

The table contains two pointers to floating-point data. The `const` after the asterisk prevents `scale` from replacing those addresses through the table. The function can still change the numbers they point to. Pass compatible native pointer views, keep both rows available for the call and verify the required length of each row in the SDK manual. Each allocation still belongs to its original owner.

## Next step

[Structs and unions](../03-structs-and-unions/index.md) — Named fields, embedded arrays and alternatives that share storage.
