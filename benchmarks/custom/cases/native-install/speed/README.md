# Native Install / Speed

```sh
python benchmarks/custom/runner/run_benchmark.py --only native-install/speed --reps 15 --results build/native-speed
```

The case builds [one shared C library](c/bridge.c) with the host C
compiler at `-O3`. CP3 uses `native-install` and a release build. Go uses
cgo, JavaScript uses Bun's built-in `bun:ffi`, and Python uses
`ctypes` with explicit signatures. Run on a 64-bit host with GCC or
Clang (`CC`), libclang, and the relevant language tools. Windows needs
a MinGW-compatible C compiler. Missing tools are listed in the report.

Each trial starts a fresh process, prepares its inputs, warms up each
loop with 16,384 calls, then measures 524,288 calls per loop. Entry
order rotates between trials. Each client times its own loop with
the same C monotonic clock. Build, load and process startup fall outside
the timer. The median is in nanoseconds per call, including the caller's
loop, conversions, C body, return and checksum. The result directory's
`speed.json` contains every sample.

| Operation | Work in each call |
| --- | --- |
| `scalar` | Pass a varying 32-bit integer and add the low byte of `17 * i + 3`. |
| `label` | Read one byte from a constant 36-byte ASCII string. |
| `names` | Read the first byte of a name in a four-element `const char *const *` table. |
| `point` | Read one field of a reused, two-integer `Point` through a pointer. |
| `write_byte` | Increment one of 32 bytes in a reusable zero-filled buffer, wrapping at 256. |
| `response` | Get one of two static C strings and add the length of the resulting language string or byte string. |

Clients prepare reusable storage once outside the timed loop. CP3 passes
a named `string[]` directly. Go, Bun and Python prepare their C pointer
tables explicitly. Bun keeps the buffers alive while C reads their
addresses. Go copies each returned string with `C.GoString`, Python uses
`c_char_p` and Bun uses `cstring`. Each binding may optimize how it
produces the length. The benchmark checks that all six sums agree with
independent formulas in both phases. A bad checksum, failed build or
runtime error fails the run. Compare repeated samples on an idle machine
before attributing a difference to the bridge.
