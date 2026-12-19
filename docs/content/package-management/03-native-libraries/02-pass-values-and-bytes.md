---
title: Pass values and bytes
---

Start with the signature in the generated binding. The same number in CP3 source can represent several C types, and a byte sequence can have a different lifetime from a string.

| Native declaration | CP3 value |
| --- | --- |
| `char`, `short`, `int`, `long`, `long long` and their signed or unsigned variants | The corresponding native integer. For example, `int` is `i32` and `unsigned int` is `u32`. `long` follows the target width and plain `char` follows the target signedness. |
| `size_t` and `ptrdiff_t` | `usize` and `isize`. |
| `float` and `double` | `f32` and `f64`. `f64` is the floating-point kind used for `double` in every project. |
| `bool`, `void`, and named enums | `bool`, no result, or the binding's named enum. |
| `const char*` | A C string passed from CP3 text. A returned string is copied and a null result becomes an empty string. |
| `const char *const *` | A `string[]` passed as a list of read-only C strings for the duration of the call. |
| `Handle *const *` for a supported native handle | An array of handles from the SDK. Pass the separate element count if the SDK declares one. |
| `std::string` and the supported `const std::string&` form | CP3 `string`. |
| `std::vector<T>`, `std::array<T, N>` of supported scalars or strings, passed by value or const reference | CP3 `T[]`. A fixed-size `std::array` input requires exactly `N` elements. Returned containers become independent CP3 arrays. |
| `const unsigned char*` followed by a length | One builtin `Buffer`. |
| Supported numeric pointer followed by an element count | One array of the mapped element type, for example `f64[]` for `const double*` or writable `double*`. Use the exact type in the generated declaration. A writable pointer must be followed by a parameter named for its length, size, count, or capacity. |

On targets that support them, `__int128` and `unsigned __int128` map to `i128` and `u128`. A C `long double` or `__float128` maps to CP3 `f128` on a toolchain with binary128 support. Calls preserve the SDK's actual floating-point format, which determines how much precision it accepts and returns. Use `--long-double-as-f64` if `f64` precision is enough for your application. See [Adapt pointers, handles, and callbacks](./03-adapt-native-apis.md) for plain structs, manual handles, and pointer contracts.

Numeric pointer parameters also accept the corresponding typed array where one exists. For example, pass a `Float64Array` to a `double*` parameter paired with an element count. If C writes into a typed-array subview, those writes reach the original array at the subview's offset when the call ends. The SDK may use this storage during the call. Use its explicit registration or another lifetime-aware API when it needs to save the address.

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

The two native parameters become one CP3 parameter. Use the same builtin `Buffer` used by the rest of the standard library — no import needed.

```ts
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

For CP3 operations on the returned or input bytes, see [Buffer](/language/14-buffers-and-binary-data/).

## Types across a package boundary

The mode that contains `import native` governs the direct C call. An exported CP3 function may then cross into a package in another mode. The conversion uses the declared types at that CP3 package boundary.

| Direction | Declared types | Result |
| --- | --- | --- |
| Native to TypeScript | `i8`, `i16`, `i32`, `u8`, `u16`, `u32`, `f32`, `f64` | `f64`. |
| Native to TypeScript | `i64`, `u64`, `isize`, `usize`, `i128`, `u128` | Exact decimal string. |
| TypeScript to native | `f64` to `f64` | Direct floating-point value. |
| TypeScript to native | `string` to an integer parameter | Parsed as an integer. Invalid text throws `SyntaxError`. An out-of-range value throws `RangeError`. |
| TypeScript to native | `f64` to an integer parameter | Compile-time error. |

For example, a native library might return an exact 64-bit sequence number. A CP3 caller can carry its decimal string without rounding it. Declaring `i128` in a CP3 package is distinct from importing a C declaration involving `__int128`. [Exact decimal strings](/language/04-numbers/04-exact-integers-and-decimal-text)
