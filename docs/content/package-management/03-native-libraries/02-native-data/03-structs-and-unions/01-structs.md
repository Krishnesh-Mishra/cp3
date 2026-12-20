---
title: "Structs and their fields"
---

## Constructing a record

The generated type name accepts an object literal. Include the fields the declaration requires and use the corresponding CP3 types.

```c
struct Point { double x; double y; };
struct Point shift(struct Point p, double dx, double dy);
void move(struct Point *p, double dx, double dy);
```

```ts
const point = sdk.Point({ x: 1.0, y: 2.0 });
const alias = point;
const shifted = sdk.shift(point, 10.0, 20.0);
console.log(point.x, shifted.x); // 1 11

sdk.move(point, 3.0, 4.0);
console.log(alias.x, alias.y);   // 4 6
```

The functions add the given distances to the coordinates. `shift` takes its first argument **by value**. It receives a copy and returns the new point. `move` takes a pointer to the original point. When it writes the fields, both `point` and `alias` observe the change.

## Nested records and fixed arrays

```c
struct Coordinates { int x; int y; };
struct Window {
    struct Coordinates origin;
    int samples[3];
};
struct Window get_window(void);
```

```ts
const window = sdk.get_window();
const origin = window.origin;
const samples = window.samples;
origin.x = 20;
samples[0] = 40;
console.log(window.origin.x, window.samples[0], samples.length); // 20 40 3
```

Both nested values refer to the same record. The declared length of `samples` supplies its bounds. When creating a `Window`, pass an array with exactly three elements and a `Coordinates` value for the origin.

## Packed records and bit fields

Some headers specify a packed layout or reserve a fixed number of bits for a field. A declaration such as `unsigned int mode : 3` reserves three bits and can store values from zero to seven. For supported packed records and named scalar bit fields in headers usable from C++, use the field names as usual. Let the native declaration determine the layout and keep values within the field's range.

## Next step

[Images and byte fields](./02-pixel-data.md) — Distinguish an embedded field from separately allocated bytes.
