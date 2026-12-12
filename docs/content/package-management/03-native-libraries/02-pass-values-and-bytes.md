---
title: Pass values and bytes
---

Start with the signature in the generated binding. The same number in CP3 source can represent several C types, and a byte sequence can have a different lifetime from a string.

| Native declaration | CP3 value |
| --- | --- |
| `char`, `short`, `int`, `long`, `long long` and their signed or unsigned variants | The corresponding native integer. For example, `int` is `i32` and `unsigned int` is `u32`. `long` follows the target width and plain `char` follows the target signedness. |
| `size_t` and `ptrdiff_t` | `usize` and `isize`. |
| `float` and `double` | `f32` and `f64`. In native mode `number` is also the floating-point kind used for `double`. |
| `bool`, `void`, and named enums | `bool`, no result, or the binding's named enum. |
| `const char*` | A C string passed from CP3 text. A returned string is copied and a null result becomes an empty string. |
| `const char *const *` | A `string[]` passed as a list of read-only C strings for the duration of the call. |
| `std::string` and the supported `const std::string&` form | CP3 `string`. |
| `const unsigned char*` followed by a length | One `Buffer` from `std/data`. |
| Supported read-only numeric pointer followed by a length | One array of the mapped element type, for example `f64[]` for `const double*`. Use the exact type in the generated declaration. |

Use `--long-double-as-f64` when the SDK takes or returns a scalar `long double` and `f64` precision is enough for your application. Exact `long double` values and `__int128` declarations require an adapter. See [Adapt pointers, handles, and callbacks](./03-adapt-native-apis.md) for plain structs, manual handles, and pointer contracts.

## Pass a list of strings

For example, an SDK takes a list of names and a separate element count.

```c
int set_names(const char *const *names, size_t count);
```

```ts
import native "demo" as sdk;

const names: string[] = ["red", "blue"];
const status: i32 = sdk.set_names(names, names.length);
```

Pass the element count when the binding asks for it. Each entry follows the usual C string rules, so use text without embedded zero characters. This mapping is for an SDK that finishes reading the list before the call returns. For an SDK that keeps any of those addresses, follow its lifetime rules through an adapter.

## Pass a byte buffer

Suppose the binding exposes the following C-compatible signature through a callable SDK header or adapter.

```c
int checksum(const unsigned char *data, size_t length);
```

The two native parameters become one CP3 parameter. Import the same `Buffer` used by the rest of the standard library.

```ts
import { Buffer } from "std/data";
import native "demo" as sdk;

const bytes = Buffer.from("CP3");
const checksum: i32 = sdk.checksum(bytes);
```

The call supplies the current byte count alongside the pointer. Use this interface for a library that reads the bytes during the call. A text parameter such as `const char*` follows the string mapping, so use an unsigned-byte pointer and an explicit length for arbitrary bytes that can contain zero.

Writable byte pointers such as `unsigned char*` and `char*` also map to `Buffer` when followed by an integral capacity. For a function declared `size_t read_bytes(unsigned char* dst, size_t capacity)`, call the name in the binding with a buffer.

```ts
const bytes = Buffer.alloc(4096);
const written: usize = sdk.read_bytes(bytes);
```

C writes into the buffer itself. For a sliced buffer, the address and capacity cover the slice. CP3 checks that the capacity fits the declared native length type. This conversion keeps the view alive through the call. For a library that keeps the address beyond the call, use a paired registration or provide a native adapter. [Keep a buffer registered with C](./03-adapt-native-apis.md#keep-a-buffer-registered-with-c)

For CP3 operations on the returned or input bytes, see [Buffer](/standard-library/11-buffer/).

## Types across a package boundary

The mode that contains `import native` governs the direct C call. An exported CP3 function may then cross into a package in another mode. The conversion uses the declared types at that CP3 package boundary.

| Direction | Declared types | Result |
| --- | --- | --- |
| Native to TypeScript | `i8`, `i16`, `i32`, `u8`, `u16`, `u32`, `f32`, `f64` | `number`. |
| Native to TypeScript | `i64`, `u64`, `isize`, `usize`, `i128`, `u128` | Exact decimal string. |
| TypeScript to native | `number` to `f64` | Direct floating-point value. |
| TypeScript to native | `string` to an integer parameter | Parsed as an integer. Invalid text throws `SyntaxError`. An out-of-range value throws `RangeError`. |
| TypeScript to native | `number` to an integer parameter | Compile-time error. |

For example, a native library might return an exact 64-bit sequence number. A TypeScript-mode caller can carry its decimal string without rounding it. Declaring `i128` in a CP3 package is distinct from importing a C declaration involving `__int128`. [Exact decimal strings](/language/07-native-types/05-decimal-string)
