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

## Measure public header coverage

Run the separate header survey with the same compiler and libclang used for the fixtures.

```sh
python tests/native-install-cases/measure_headers.py --cp3c path/to/cp3c
```

The survey installs eight vendored headers into a temporary project. Add `--libpq-header path/to/libpq-fe.h` to include PostgreSQL. Use `--json` for rejection reasons. A missing SDK or failed install fails the survey.

Each SDK contributes one entry per distinct public C function name reported as accepted or rejected. Multiple names for one C symbol count once. The survey excludes macro expressions, C++ templates, methods, hidden dependencies and declarations the installer skips silently. A name with at least one accepted signature counts as accepted. The total weights libraries by their number of names. This measures the selected headers on the current target. Runtime behavior requires separate link and execution checks.

## Coverage

| Case | Behavior checked |
| --- | --- |
| `guarded` | Guarded C header checks formerly in `buffers`, `callback`, `globals-and-macro`, `manual-handles`, `records-and-output`, `scalars`, and `tagged-union`: shortened and original function names, exact wide integers, booleans, input/returned/null strings, and enum inputs/results; a real C struct returned by value, by-value input, pointer mutation through a CP3 alias, a CP3 field write observed by C, and a final `int *out_count`; a null handle, opaque handle value, const C pointer parameter, receiver-call syntax, and explicit close observed by C; writable byte and character pointers, read-only input, view offset and aliasing, and rejection when capacity does not fit a narrow C size; capture of a CP3 local, result passed back through C, error propagation after C returns, and bridge cleanup for a later call; both widths in the supported tagged union and rejection of an unexpected tag; live global writes seen by C, read of a const global, and evaluation of each macro argument once. |
| `bare-c` | C header without an `extern "C"` guard; a real C archive must link to the resulting call. |
| `standalone-library` | On Windows, link and run against a DLL supplied without an import archive. Other platforms use the C archive. |
| `forwarded-api`, `forwarded-api-reject` | Select the language of a forwarding header, pass arrays of records with C++ conversion operators and read-only tables of numeric pointers, and forward C callbacks returning native storage. |
| `readonly-global` | Compile-time rejection of an assignment to a C const global. |
| `cpp-template` | Integer, floating-point, and string calls through one imported function template. |
| `extensions` | Extension-header checks formerly in `opaque-void-pointer`, `output-handle`, `variadic`, `writable-integer-arrays`, and `writable-void-buffer`: a raw C handle carried through `void *`, including null detection, reuse, and explicit close; an annotated `Db **out` receives a handle on success and throws on a nonzero C status; a C formatter receives strings and numbers, and a C argument reader sees the default C promotions for `i8` and `f32`; a native writable `int *` updates both an `Int32Array` view and a regular `i32[]`; an annotated `void *` byte buffer writes into a CP3 buffer view and accepts an empty buffer. |
| `opaque-void-pointer-rejects-string` | Passing a string in place of an opaque pointer produces a compiler diagnostic. |
| `c-only-header` | An external C function links through the generated header when the original header contains C-only syntax. |
| `record-layout` | Packed and bit-field access, an opaque flexible-array allocation, and opt-in `long double` conversion. |
| `pointer-contracts` | Pointer-contract checks formerly in `borrowed-image-record`, `copied-native-buffer`, `retained-native-buffer`, and `scalar-pointer-outputs`: an inline CP3 object supplies a buffer view and scalar fields to a native record; borrowed native bytes are copied into an owned CP3 buffer; C can write through a saved view and CP3 releases its pin after unregister; exact native scalar output slots and explicit cleanup of a handle from a `void` function. |
| `queued-callback` | A C thread enqueues a scalar, and CP3 dispatches it, reports listener errors, and unregisters. |
| `registration-manual`, `registration-group`, `registration-thread` | Transfer a registration and its result, reuse released slots, pair SDK operations, forward C function pointers, and deliver copied strings from a C thread. |
| `registration-reject`, `registration-branch`, `registration-signature` | Diagnose a missing release, an early exit, an incomplete registration pair or an incompatible callback. |
| `native-types`, `native-types-reject` | Check sized arrays, views, wide text, string tables, enum statuses, handle outputs and file ownership. |
| `native-tables`, `native-tables-reject` | Check record arrays, write-back through aliases, factory-created records with pointer fields, enum arrays, fixed table lengths, element types and large string and handle lists. |
| `native-slots`, `native-slots-reject` | Check writable handle tables, SDK-owned text and function slots, nested callables, boolean pointers, named outputs with and without a status, null results and UTF-8 byte counts. |
| `stdio-file-owners` | Use a C stream from the included standard header, then close an existing CP3 file through C and check its alias. |
| `header-tree`, `header-tree-reject` | Follow nested includes and cycles, resolve a system declaration, and reject an unavailable path or a dependency used at the wrong level. |
| `general-tagged-union` | A four-way scalar union, including an exact unsigned 64-bit value. |
| `scalar-expression-macros`, `scalar-macro-rejects-call` | Supported scalar expressions and rejection of a macro that calls a function. |
| `abi-target-mismatch` | The build rejects a binding installed for an incompatible target. |
| `argument-lists` | Argument-list checks formerly in `c-string-arrays` and `typed-native-argument-slots`: C receives the strings in order through `const char *const *`, including an empty string, and accepts a zero-length list; C reads exact `u64`, `i32`, and `f32` values through one opted-in `void **` argument and receives null through another. |
| `native-argument-slots-reject-untyped` | CP3 rejects literals without an explicit native type. |
| `numeric-array-widths` | Numeric array writes, length overflow, empty arrays, and exact 128-bit scalar round trips. |
| `multiple-synchronous-callbacks` | Same-signature callbacks in one call, nesting, errors, and cleanup. |
| `borrowed-pointer-views` | Unknown and known lengths, zero-copy writes, passing views back to C, bounds checks, and null or invalid native lengths. |
| `borrowed-pointer-views-reject-invalid` | Diagnostics for unknown lengths, writes to read-only storage, and fractional element counts. |
| `aggregate-records` | Nested struct aliases, fixed array views that retain the parent, pointer fields, and selecting the active scalar member of an untagged union. |
| `aggregate-records-reject-invalid` | Diagnostics for replacing a fixed array field, an initializer of the wrong length, and a union with multiple initialized fields. |
| `native-callable-pointers` | A read-only function table, a returned function pointer, and a null pointer that fails cleanly when called. |
| `native-multiple-outputs` | Interleaved input and output slots, exact wide outputs, and a nonzero SDK status. |
| `cpp-construction-defaults` | Direct public construction, static method calls, omitted C++ defaults, explicit arguments, and scope-based destruction. |
| `cpp-construction-defaults-reject-arity` | Diagnostics for excess constructor arguments and missing required function arguments. |
| `cpp-overload-selection` | Width-based and literal selection for free functions, constructors, static methods, and instance methods. |
| `cpp-overload-selection-reject-invalid` | Diagnostics for ambiguous or unsupported overload arguments. |
| `native-handle-array` | Passing a list of typed C handles with an explicit element count. |
| `cpp-sequences` | C++ vectors and fixed-size arrays, copied results, and fixed-length validation. |
| `flexible-array-fields` | Accessing an SDK-owned C flexible array field through a caller-sized zero-copy view. |
| `native-callback-payloads` | Synchronous callbacks with strings, null strings, and borrowed scalar pointers. |
| `native-queued-text` | Queued string payloads survive mutation of the native source buffer and handle null strings. |
| `extended-floating-point` | Exact long-double ABI calls, binary128 literals and text parsing, formatting, comparisons and checked integer conversion. |
| `native-pointer-casts-and-nesting` | Casting opaque addresses, passing bounded views to C, nested pointer slots, pointer mutation and alignment checks. |
| `native-pointer-casts-reject-readonly` | Reject writes and mutable C parameters when the source pointer is read-only. |
| `cpp-borrowed-and-smart-pointers` | Shared and unique ownership, reference and pointer results, const reads, a multiply inherited C++ object, and null receiver checks. |
| `cpp-borrowed-const-reject-write` | A mutable method is unavailable through a const native reference. |
| `native-scalar-pointer-inputs` | Passing scalars and null to single pointer arguments, retaining call storage in returned views, and editing a returned value. |
| `cpp-template-arguments` | Independent type deduction, explicit type arguments, and integral template argument instantiation. |
| `cpp-template-arguments-reject-invalid` | Compile-time rejection of missing type arguments and non-integral template values. |
| `cpp-values` | C++ value checks formerly in `cpp-exception`, `cpp-input-conversion`, and `cpp-owned-value`: a C++ exception reaches a CP3 catch block as an error with the native message and a subsequent call succeeds; C++ constructs a temporary input adapter from an imported object for a function call; C++ returns a class by value, CP3 aliases share the object, method calls and reference arguments see its current value, and its destructor releases it at the end of the scope. |
| `native-package-consumer` | A fresh TypeScript-mode application installs a `.cp3pak` and calls a named native-mode export that creates and passes a C++ object. |
| `async-native-io` | Async native I/O checks formerly in `async-poll-custom-status`, `async-poll-default-status`, `async-poll-failed`, `async-poll-unknown-and-ambiguous`, `async-poll-timeout`, `async-poll-abort`, `async-wait-readwrite`, `async-run-blocking`, `async-run-blocking-queue`, and `async-from-callback`: object-form `io.pollUntilDone` with custom numeric status codes over a real socketpair (reading polls wait for readiness, then the done code resolves with the full lifecycle event order) and with default status codes, plus the legacy two-argument form on a second job; custom and default failed poll codes reject with `std/io: poll failed with code <code>` and fire `onError` then `onFinally`; a poll code matching no state rejects as unknown, and a code matching two states rejects as ambiguous, with the exact pinned messages; `io.pollUntilDone` on a never-ready socket times out with `std/io: timed out after <ms> ms` and fires `onTimeout` then `onFinally`, and aborted mid-wait via `AbortController.abort(reason)` plus a pre-aborted signal that rejects before `poll` is ever called; `io.waitReadWrite`/`io.waitWritable` resolve on a ready socket with signal and timeout options and `io.waitReadable` on a never-ready socket rejects with the timeout message; capture-free `io.runBlocking` over a native call (success value, a thrown error routed to `onError`, a two-worker pool pair, and a running job rejected by timeout) with concurrency bounds proven by fixture counters (ephemeral workers run one job at a time at peak 1, a two-worker pool peaks at 2, and a timed-out queued job never runs); a queued native callback bridged through `io.fromCallback` (a real C thread enqueues the value, main-thread dispatch resolves it, and unsubscribe runs before `onFinally` completes). |
| `async-run-blocking-rejects-capture` | Compile-time rejection of a `io.runBlocking` closure that captures a variable. |

These fixtures measure the covered behavior. They do not establish a percentage of compatibility across C libraries.
