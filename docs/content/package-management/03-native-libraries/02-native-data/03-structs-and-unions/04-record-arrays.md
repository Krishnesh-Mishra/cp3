---
title: "Arrays of records"
---

## Passing a sequence of points

```c
typedef struct Point { int x; int y; } Point;
void adjust(Point items[2]);
int sum(const Point items[], size_t count);
```

```ts
const first = sdk.Point({ x: 1, y: 2 });
const second = sdk.Point({ x: 3, y: 4 });
const points = [first, second];
sdk.adjust(points);
console.log(first.x, second.x);
console.log(sdk.sum(points, points.length));
```

`adjust` requires at least two points. CP3 checks that minimum before the call. The empty brackets in `sum` give no fixed size. Supply the number of points as the second argument, in elements.

## Following a write

C expects the records to occupy consecutive locations. For this call, it receives a sequence containing the current values of the points. When `adjust` returns, changes are copied back in index order. The variables `first` and `second` refer to the original objects and show their updated fields. For `sum`, `const` means the library reads the records.

Use distinct objects when each position needs its own result. If two entries refer to the same object, writing the later result back to that object can replace the earlier result.

## Lifetime

The array passed to C lasts for the call. The library must finish using its address before returning. If a field inside a struct is itself a pointer, keep its target available according to the SDK's rules. For a table of addresses such as `Point *const items[]`, see [lists of handles](../04-handles/01-open-and-close.md#a-list-of-handles).

## Next step

[Resource handles](../04-handles/index.md) — Connections, output handles, device addresses and open files.
