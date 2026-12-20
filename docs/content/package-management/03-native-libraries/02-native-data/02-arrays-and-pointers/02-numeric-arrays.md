---
title: "Numeric arrays and counts"
---

## Fixed and variable lengths

Look at the brackets in the C declaration. A number inside the brackets gives CP3 a minimum length to check before the call.

```c
void write_bytes(unsigned char data[4]);
void swap_values(int values[2]);
int read_values(const int values[], size_t count);
```

```ts
const data = Buffer.from("......");
sdk.write_bytes(data.subarray(1, 5)); // writes into the original four middle bytes

const samples: i32[] = [3, 5, 7];
sdk.swap_values(samples);            // [5, 3, 7]
const total = sdk.read_values(samples, samples.length); // 15
```

For a writable byte array use a `Buffer`. For a numeric array use the matching CP3 element type or a supported typed array. Allocating a length and reserving capacity are different operations. An empty array has no elements available for C to write.

## Check counts and units

Passing three bytes to `write_bytes` fails before C runs. For `values[]` there is no fixed minimum. The generated signature shows whether the count remains a separate argument. Pass a count in the units specified by the SDK. A count of four `i32` elements usually means sixteen bytes.

## Pointer and count pairs

```c
size_t samples(int *dst, size_t capacity);
void scale_double(double *values, size_t count);
```

```ts
const readings = new Int32Array(4);
const written = sdk.samples(readings.subarray(1, 3));
console.log(readings[1], readings[2]);

const values: f64[] = [1.0, 2.5];
sdk.scale_double(values);
```

For a supported numeric pointer and a following element count the binding can derive the count. Here `samples` receives room for two integers and the writes reach positions 1 and 2 in `readings`. `scale_double` receives two doubles. It can also accept a `Float64Array`.

Use the exact element type shown in `index.cp3`. For writable pointers the name of the following parameter helps identify a length, size, count or capacity. When the signature lists a separate count, as in `read_values` above, supply it explicitly and never exceed the available element count.

Treat the inputs as borrowed for the call. For long-lived byte storage, see [buffer registrations](../01-text-and-bytes/04-retained-buffers.md).

## Next step

[Views of native memory](./03-pointer-views.md) — Establish a length, check indexes and move through an array.
