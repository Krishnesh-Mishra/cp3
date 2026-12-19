# pidigits

The original CP3 implementation follows the sequential unbounded spigot method of Jeremy Gibbons specified by the [Benchmarks Game](https://benchmarksgame-team.pages.debian.net/benchmarksgame/description/pidigits.html). CP3 drives both endpoint extractions, consumes the next term, emits confirmed digits, and formats groups of ten. The C adapter only exposes arbitrary-precision register operations backed by the system [GNU MP library](https://gmplib.org/); it contains no Ï€ algorithm or stored digits.

Build prerequisites on Linux: GMP development files (e.g. Debian `libgmp-dev`), `pkg-config`, a C compiler, `ar`, and a libclang supported by CP3. Set `CP3_LIBCLANG` to the installed shared library when the compiler cannot discover it. The suite's runner compiles the small adapter and installs its local native bindings in the external scratch build before launching the workload; no GMP source or binary is bundled here. Timing, if later authorized, must exclude setup, disclose the GMP version and linkage, use the same sequential algorithm, and avoid treating unlike arbitrary-precision backends as isolated language-overhead evidence.

## Common workload

Use the sequential unbounded integer spigot. Compare the floor at endpoints three and four, emit only matching digits, otherwise consume the next term. Format ten digits per line.

Small CLI arguments: `['30']`. The suite manifest pins the same official input/output fixtures for every entry. The performance profile uses the published larger arguments and an independently supplied output oracle.

Each language implements the workload in its own source folder. The runner compiles before measurement and verifies the exact output of every run using the common oracle.
