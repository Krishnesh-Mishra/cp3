---
title: "Single values and output parameters"
---

## One input

```c
int read_port(const int *value);
int *square(int *value);
```

```ts
const port: i32 = 3000;
console.log(sdk.read_port(port));
const squared = sdk.square(12);
console.log(squared[0]); // 144
```

A scalar pointer input can receive a CP3 number of the corresponding type. The library receives storage for that value. In this example `square` updates the supplied integer and returns its address. The returned view keeps the temporary available when necessary. The original CP3 number remains independent. Pass `null` only when the library accepts an absent input.

## One output

Suppose a function writes the number of jobs into a caller-provided integer.

```c
void job_count(int *out);
```

```ts
const count: i32 = sdk.job_count();
```

A `void` function with a final writable scalar pointer called `out` or beginning with `out_` can return that scalar to CP3. For example, `void measure(double *out_value)` produces an `f64` result.

## Several outputs

```c
void measure(int *out_low, int seed, double *out_high);
```

```ts
const range = sdk.measure(3);
console.log(range.low, range.high);
```

Each supported numeric or boolean output contributes a field. The portion after `out_` gives its name. The other parameters remain in their original order. Here `seed` is the only input.

## Status and outputs

```c
/** @cp3 scalar_output_zero_success */
int describe(int id, int *out_count, unsigned long long *out_total);
```

```ts
try {
  const info = sdk.describe(0);
  console.log(info.count, info.total);
} catch (error) {
  console.log(error.message);
}
```

This annotation states that a zero `int` result means success. Any other status raises an error before CP3 reads the outputs. The same rule works with a single scalar output. Use the annotation only if the library guarantees that interpretation of the status.

## Next step

[Numeric arrays and counts](./02-numeric-arrays.md) — Supply elements, respect fixed bounds and update a typed subarray.
