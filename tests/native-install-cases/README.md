# Native-install verification

This suite verifies the native SDK boundary with real compiler and linker inputs. It uses the CP3 CLI harness's separation of exit codes, output, and diagnostics, plus the main runner's bounded subprocess handling.

1. Compile the C sources in `sdk/src/` as C11 and archive them as `libcp3_native_install_fixture.a`. Headers and implementations are separate.
2. For each case, create a fresh native-mode CP3 project, run `cp3c native-install` against the selected SDK header, then use the generated binding through `import native`. The package case publishes an archive and installs it in a separate consumer. Run cases compare exact output after normalizing line endings. Rejection cases check for the expected compiler diagnostic.

The C++ cases use separate header-only SDKs. The C archive supplies all symbols used by the C bindings. The cases make no network calls and require no vendor SDK or GPU.

## Running

Use Python 3.9 or newer, a built CP3 compiler, a suitable libclang, and a C compiler and archiver for the target that CP3 builds for. The C compiler must accept GNU-style arguments, for example Clang or GCC. The runner builds fixtures and never rebuilds the CP3 compiler. If discovery cannot find libclang, point `CP3_LIBCLANG` at its library file.

```text
python tests/native-install-cases/run_native_install_cases.py --cp3c path/to/cp3c
python tests/native-install-cases/run_native_install_cases.py --cp3c path/to/cp3c --filter buffers --keep
```

The runner uses the same default compiler locations as the language runner and also looks on `PATH`. Pass `--cc` and `--ar` to select specific tools, or set `CC` and `AR` to executable names. If Clang needs a different target than its default, use `--target <triple>` to pass it to both Clang and `native-install`. CP3's build toolchain must target that same ABI. Use repeated `--cflag=FLAG` for C toolchain-specific options and `--timeout SECONDS` to adjust the per-command timeout.

Failed runs are retained under `build/scratch/native-install-cases/`. Use `--keep` to retain successful runs too. Each retained case contains its generated `.cp3/native/<binding>/index.cp3` and `native.json` after a successful install. The runner exits 0 when all selected cases pass, 1 on a build, installation, or assertion failure, and 2 for invalid arguments or missing tool executables.

## Coverage

| Case | Behavior checked |
| --- | --- |
| `scalars` | Guarded C header, shortened and original function names, exact wide integers, booleans, input and returned strings, null C strings, enum inputs and results. |
| `bare-c` | C header without an `extern "C"` guard; a real C archive must link to the resulting call. |
| `records-and-output` | Real C struct returned by value, by-value input, pointer mutation through a CP3 alias, a CP3 field write observed by C, and a final `int *out_count`. |
| `manual-handles` | Null handle, opaque handle value, const C pointer parameter, receiver-call syntax, and explicit close observed by C. |
| `buffers` | Writable byte and character pointers, read-only input, view offset and aliasing, and rejection when capacity does not fit a narrow C size. |
| `callback` | Capture of a CP3 local, result passed back through C, error propagation after C returns, and bridge cleanup for a later call. |
| `tagged-union` | Both widths in the supported tagged union and rejection of an unexpected tag. |
| `globals-and-macro` | Live global writes seen by C, read of a const global, and evaluation of each macro argument once. |
| `readonly-global` | Compile-time rejection of an assignment to a C const global. |
| `cpp-template` | Integer, floating-point, and string calls through one imported function template. |
| `variadic` | A C formatter receives strings and numbers, and a C argument reader sees the default C promotions for `i8` and `f32`. |
| `opaque-void-pointer` | A raw C handle carried through `void *`, including null detection, reuse, and explicit close. |
| `opaque-void-pointer-rejects-string` | Passing a string in place of an opaque pointer produces a compiler diagnostic. |
| `writable-void-buffer` | An annotated `void *` byte buffer writes into a CP3 buffer view and accepts an empty buffer. |
| `output-handle` | An annotated `Db **out` receives a handle on success and throws on a nonzero C status. |
| `writable-integer-arrays` | A native writable `int *` updates both an `Int32Array` view and a regular `i32[]`. |
| `c-only-header` | An external C function links through the generated header when the original header contains C-only syntax. |
| `record-layout` | Packed and bit-field access, an opaque flexible-array allocation, and opt-in `long double` conversion. |
| `scalar-pointer-outputs` | Exact native scalar output slots and explicit cleanup of a handle from a `void` function. |
| `copied-native-buffer` | Borrowed native bytes are copied into an owned CP3 buffer. |
| `borrowed-image-record` | An inline CP3 object supplies a buffer view and scalar fields to a native record. |
| `retained-native-buffer` | C can write through a saved view and CP3 releases its pin after unregister. |
| `queued-callback` | A C thread enqueues a scalar, and CP3 dispatches it, reports listener errors, and unregisters. |
| `general-tagged-union` | A four-way scalar union, including an exact unsigned 64-bit value. |
| `scalar-expression-macros`, `scalar-macro-rejects-call` | Supported scalar expressions and rejection of a macro that calls a function. |
| `abi-target-mismatch` | The build rejects a binding installed for an incompatible target. |
| `c-string-arrays` | C receives the strings in order through `const char *const *`, including an empty string, and accepts a zero-length list. |
| `typed-native-argument-slots`, `native-argument-slots-reject-untyped` | C reads exact `u64`, `i32`, and `f32` values through one opted-in `void **` argument and receives null through another. CP3 rejects literals without an explicit native type. |
| `cpp-owned-value` | C++ returns a class by value. CP3 aliases share the object, method calls and reference arguments see its current value, and its destructor releases it at the end of the scope. |
| `cpp-input-conversion` | C++ constructs a temporary input adapter from an imported object for a function call. |
| `native-package-consumer` | A fresh TypeScript-mode application installs a `.cp3pak` and calls a named native-mode export that creates and passes a C++ object. |
| `cpp-exception` | A C++ exception reaches a CP3 catch block as an error with the native message. A subsequent call succeeds. |

These fixtures measure the covered behavior. They do not establish a percentage of compatibility across C libraries.
