---
title: "Structs and unions"
---

## Definitions

A **struct** groups related values under one name. A point can contain both an x-coordinate and a y-coordinate. A **union** gives several names and types to the same storage. A reading might contain either an integer measurement or a decimal measurement.

```c
struct Point { double x; double y; };
union Reading { int integer; double decimal; };
```

```ts
const point = sdk.Point({ x: 2.0, y: 3.0 });
const reading = sdk.Reading({ integer: 12 });
console.log(point.x, point.y, reading.integer);
```

The point has two independent fields. A write to `x` leaves `y` unchanged. For the reading, writing `decimal` replaces the value previously stored through `integer`. The library's contract determines which field to read.

## Contents of this section

1. [Structs and their fields](./01-structs.md) — Pass a record by value or allow a function to change it.
2. [Images and byte fields](./02-pixel-data.md) — Distinguish an embedded field from separately allocated bytes.
3. [Tagged and untagged unions](./03-unions.md) — Determine which member of a union to read.
4. [Arrays of records](./04-record-arrays.md) — Pass several structs together and follow changes to their fields.
