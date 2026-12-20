---
title: Pass fixed and variable arrays
---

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

Treat these array arguments as borrowed for the duration of the call. For APIs that keep a pointer, follow the [buffer registration rules](./03-adapt-native-apis.md#keep-a-buffer-registered-with-c).
