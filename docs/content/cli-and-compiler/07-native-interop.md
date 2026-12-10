---
title: Native packages and ABI boundaries
---
CP3 can call existing C and C++ libraries, referred to here as "**native**" code predating the CP3 program. This lesson describes how to use that interface safely. In summary: **across the boundary, the wrapper is responsible for memory ownership, calling conventions, and error behaviour**, as in a thin C shim, because the generated bindings constitute such a shim.

## Definitions

- **Native code**: machine code compiled from C, C++, Rust, or similar languages, shipped as libraries and headers.
- **SDK**: a native library plus its header files (the list of functions it offers).
- **Binding**: a generated CP3-facing description of an SDK — which functions exist, what types they take, which libraries to link.
- **FFI** (foreign function interface): the boundary at which CP3 values become native calls and native results return.
- **ABI** (application binary interface): the low-level agreement, covering register and stack layout, argument order, and cleanup responsibility, that both sides must honour exactly. A violation may cause crashes unrelated to program logic.
- **Handle**: an opaque identifier for a native-side object (a socket, a connection). CP3 observes a value; the meaning resides across the boundary.

## Two meanings of "native"

1. **Native scalar types** (`i32`, `u64`, `f64`, …): a vocabulary for fixed-width numbers, selected by a package's `typeSystem: "native"` mode. These describe values *inside* CP3; they declare no foreign functions. See the language chapter on [project type modes](/language/07-native-types/01-project-type-system).
2. **Native bindings**: generated packages describing real SDKs, imported with `import native`. These constitute the FFI boundary, and they are **native-mode only**: running `cp3c native-install` inside a `"typescript"` package is refused, and writing `import native "id" as alias` in a typescript-mode package is a compile error (`native bindings require a native-mode package`). A typescript-mode consumer can still use a *package* that internally wraps a binding — values cross the package boundary by the conversion table below.

## Generating a binding: `cp3c native-install`

```sh
cp3c native-install /path/to/sdk --name my-sdk
cp3c native-install /path/to/sdk --include /path/to/sdk/include --lib-dir /path/to/sdk/lib --link mylib
cp3c native-install --help
```

`native-install` reads the SDK headers with **libclang** (loaded at runtime from the installed LLVM; CP3 includes no parser for this purpose) and writes a binding under `.cp3/native/<id>/`: a generated CP3 surface plus `native.json` metadata, including the target triple used by the type table. Consuming projects receive bindings in the same manner. A `.cp3pak` may carry binding metadata and artifacts so that consumers obtain them at install time. Do not edit a copied `native.json` manually in a consuming project.

Its own flags (this command parses its arguments itself, including `--help` and `--json`; repeatable flags may be given multiple times, and `--name value`/`--name=value` are both accepted):

| Flag | Default | Meaning |
| --- | --- | --- |
| `--include <dir>` | — | Extra header search directory. Repeatable. |
| `--define <name[=val]>` | — | Preprocessor definition. Repeatable. |
| `--lib-dir <dir>` | — | Library search directory for linking. Repeatable. |
| `--link <name>` | — | Library to link against. Repeatable. |
| `--name <id>` | the project's `package.json` name | Binding identifier used by `import native "<id>"`. |
| `--out <dir>` | `.cp3/native` | Binding root. |
| `--force` | off | Overwrite an existing binding. |
| `--dry-run` | off | Print the plan; write nothing. |
| `--json` | off | Stable machine-readable output. |
| `--verbose` | off | Show discovery details. |
| `--help`, `-h` | — | Print usage and exit `0`. |

Exit codes: `0` success, `1` bind/write failure, `2` usage error. A refused run inside a typescript-mode package is an error before any binding is written.

**A generated binding still needs review.** Clang can parse headers; only the library defines the contract that matters — calling convention, ownership, error behaviour, thread safety. A binding that compiles is not automatically a binding that is correct.

## Using a binding from CP3

An installed binding becomes an importable module. Native handles should be confined to one small **wrapper module** that implements the boundary contract; the remaining program code uses ordinary CP3:

```ts
import io from "std/io";
import native "my-sdk" as sdk;

export async function waitForSocket(handle: number): Promise<undefined> {
  await io.pollUntilDone(
    () => sdk.socket(handle),    // re-read every iteration: connect can change the fd
    () => sdk.progress(handle),  // io.POLL_READING | io.POLL_WRITING | io.POLL_DONE | io.POLL_FAILED
  );
}
```

Blocking native calls block the event loop; wrapping such a call in `async` does not make it suspend. There is no `import native async "..."` syntax and no offload pool. A library with no pollable descriptor must be called synchronously or from a worker, and the resulting blocking duration should be documented at the call site.

## The C-type mapping table

Parameters and returns map through one static table in the binder. Arithmetic C types become CP3 native types; `double` becomes CP3's floating type (`number`/`f64`, the same underlying kind); bound classes and enums keep their identity; `std::string` and `const char*` become `string`.

| C type | CP3 type |
| --- | --- |
| `signed char` | `i8` |
| `unsigned char` | `u8` |
| `short` | `i16` |
| `unsigned short` | `u16` |
| `int` | `i32` |
| `unsigned int` | `u32` |
| `long long` | `i64` |
| `unsigned long long` | `u64` |
| `float` | `f32` |
| `double` | `f64` (CP3 `number`) |
| `bool` | `bool` |
| `size_t` | `usize` |
| `ptrdiff_t` | `isize` |
| `long` | target width: 4 bytes → `i32`, 8 bytes → `i64` |
| `unsigned long` | target width: 4 bytes → `u32`, 8 bytes → `u64` |
| plain `char` | `i8` where the target's char is signed, `u8` where unsigned |

`long`, `unsigned long`, and plain `char` follow the **target triple recorded in the binding's `native.json`**, not the machine running the compiler (LP64 Unix means 8-byte `long`; LLP64 Windows means 4-byte). Any other C type — pointers in general, `long double`, `int128_t`, `wchar_t`, function pointers, unbound structs — is recorded in the binding but becomes a compile error **only when the function or field using it is referenced** by CP3 code. A declared-but-unused function with an unmapped type is not an error. A const arithmetic pointer is legal only as half of a pointer+length parameter pair.

## Package-boundary conversions

Each package compiles in its own mode. Values crossing a package boundary convert from the **declared** types on the two sides; there is no other coercion across a boundary:

| Direction | Declared types | Conversion |
| --- | --- | --- |
| native → typescript | `i8 i16 i32 u8 u16 u32 f32 f64` | `number` (exact) |
| native → typescript | `i64 u64 isize usize i128 u128` | Decimal string (exact) — see [Decimal String](/language/07-native-types/05-decimal-string) |
| typescript → native | `number` → `f64` | exact |
| typescript → native | `string` → integer-typed parameter | parsed at the boundary; invalid text → `SyntaxError`, out of range → `RangeError` |
| typescript → native | `number` → integer-typed parameter | compile error (no silent truncation) |
| anything else | — | compile error |

Inside one package there is exactly one mode; cross-mode values move only through this table, emitted from the declared parameter and return types.

## Boundary contract documentation

For every exposed operation, document the following items and then test them:

- the exact symbol and calling convention;
- the native types and their CP3 mapping (the table above);
- who creates and destroys each resource;
- whether pointers can be null;
- whether buffers are copied or borrowed, and for how long;
- thread-safety requirements;
- how native failures become CP3 errors or result values;
- the required headers, libraries, and target flags.

Until those items are documented, the binding does not constitute a safe interface, regardless of the appearance of the declaration.

## Ownership and lifetime

CP3 reference counting does not extend across the native boundary. A native handle may outlive, or may be invalidated before, any CP3 value:

- Choose **one** ownership contract: the wrapper owns and destroys; the caller owns and must keep alive; or a documented retain/release pair controls it — and apply it consistently.
- A foreign pointer held in a CP3 object is opaque to the checker. Store a handle or identifier, not an address that CP3 is expected to keep alive.
- Rust types like `String`/`Vec<T>` are not C ABI. Interop with Rust means an explicit `extern "C"` surface with plain C-compatible values or opaque handles, matched by the CP3 declarations.

## Errors and unwinding

Do not let a C++ exception or a Rust panic cross the boundary unless the contract is designed for it. Convert failures on the raising side into a documented status, or into a CP3 error value on the consuming side. For callbacks, state which thread invokes them and whether they can fire after the initiating call returns.

## Layout and target assumptions

Struct layout varies with compiler, target, packing, and ABI. Never map a native struct to a CP3 record by field name; agree on an explicit C-compatible layout, and test size/alignment/field order per supported target. Use fixed-width integers at the boundary, and convert to `number` only after range-checking, because `number` cannot exactly represent every 64-bit integer.

## Link troubleshooting

A successful `cp3c check` result provides no evidence concerning linking. When a build fails at the native stage, inspect the full compile and link command (`--verbose` prints it), the library search paths, dependency order, target architecture, runtime dependencies, and symbol versions. A binding may be target-specific; test every operating system and architecture claimed to be supported, and record the CP3, libclang, SDK, and library versions with the binding.

## Related pages

- [Native toolchains](./05-native-toolchains.md)
- [Project settings and build cache](./09-project-settings-and-cache/index.md)
- [Native scalar type limitations](/language/07-native-types/04-limitations)
- [Thread safety and ownership boundaries](../internal-engineering/04-async-non-blocking-io.md)
