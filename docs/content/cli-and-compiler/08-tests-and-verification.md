---
title: Tests and compiler verification
---
Two distinct testing activities must be distinguished:

1. **Testing CP3 programs** — `cp3c test` (described in [Test your programs](./01-cli-commands/06-test.md)). This page does not repeat that description.
2. **Testing the compiler itself** — the repository conformance suite, packaging suites, compiler build, and benchmarks. That subject is covered here, for contributors modifying CP3 and for anyone verifying a compiler claim.

The governing principle is as follows: **a test proves only the layer it exercises.** A parser test does not prove that generated C++ compiles. A successful build does not prove runtime output, edge cases, or diagnostics. Each claim must be matched to a test at its own layer, and the verified layers must be stated exactly.

## The conformance runner

From the repository root:

```powershell
python tests/runner/run_tests.py
python tests/runner/run_tests.py --filter typed-arrays --no-bench
python tests/runner/run_tests.py --filter v0-2-5 --no-bench
python tests/runner/run_tests.py --jobs 1 --verbose
python tests/runner/run_tests.py --help
```

These `--filter`, `--no-bench`, `--jobs`, `--verbose`, `--json`, `--timeout`, `--progress`/`--no-progress`, `--bench`, `--bench-args`, `--strict-ambiguous`, `--write-registry`, `--cp3c`, `--no-package-tests`, and `--package-test-args` flags belong to this **Python runner** — not to `cp3c`. (`cp3c test` has no filter flag; see the linked lesson.) The runner accepts a path to a specific `cp3c` binary via `--cp3c`; otherwise it uses the compiler in the build tree. Confirm the available flags with `--help` in the checkout rather than copying a command from an older report.

Cases live under `tests/cases` in two layouts:

- a named `main.cp3` paired with `output.json` inside a case directory;
- a flat `<name>.cp3` paired with `<name>.expect.json`.

Read `tests/cases/README.md` and the runner discovery code before adding a fixture; helper modules may be located beside the entry source. Do not move a case between layouts without checking helper-path assumptions, and do not edit an expected output merely to make a change pass. If the intended semantics have changed, update the contract deliberately and state the reason the previous expectation was incorrect.

## Check-mode and run-mode cases

- A **`mode: "check"`** case validates front-end behaviour only: parser acceptance, module lookup, type rules, diagnostics. It cannot prove code generation emits valid C++, that linking works, or that runtime behaviour is right.
- A **`mode: "run"`** case builds and executes the program, then checks observable output and process status: code generation, runtime helpers, standard-library behaviour. Include empty, boundary, and error cases when they are part of the contract.
- An error case should pin the diagnostic **code** and the relevant location or message fragment where the harness supports it — assert the public failure contract, not the entire incidental wording. If a feature is *expected* to fail at a specific stage, assert that stage instead of accepting a subsequent unrelated C++ failure.

## Additional test suites

- **Module-boundary cases** (`tests/cases/v0-2-5/`, one command per case): names must resolve in the importing module, `cp3c check` must report what `cp3c build` reports, the checker must agree with TypeScript-style expectations. `tests/cases/v0-2-5/README.md` lists every case and the defect it pins. Focus them with `--filter v0-2-5 --no-bench`.
- **Packaging corpus** (`tests/v0.2.5/package-test/`): whole scenarios — build a package, pack it, install it, consume it from another project — driven by its own runner (`python tests/v0.2.5/package-test/runner.py --verbose`). It runs after the language corpus; `--no-package-tests` skips it and `--package-test-args` forwards options to it.

Use `--jobs 1` when isolating ordering, resource, or intermittent issues; `--verbose` shows each case.

## Compiler build as a separate verification gate

```powershell
cmake --build build
```

CMake reuses object files while inputs remain current and may reconfigure when `CMakeLists.txt` or configure dependencies change. A successful compiler build proves that the compiler *compiles and links*; it executes no conformance cases. Building `.cp3` programs uses the `cp3c` commands and is a separate activity (see the [overview](./00-overview.md)).

## Separate performance verification

Performance claims need: unchanged benchmark source, a compiler rebuilt with the intended code, verified program output, repeated measurements, and evidence in the generated code for the claimed transformation. The benchmark runner's documented subset and repetition flags are:

```powershell
python benchmarks/runner/run_benchmark.py --only typed-array-sum --reps 7
```

(`--only <task[,task...]>` selects tasks; `--reps N` sets independent trials per entry; `--hello-reps N` sizes the hello-world entry — all runner flags, forwarded to the benchmark engine, not `cp3c` flags.) Report median and variation, not only the best run. Keep benchmark results separate from correctness conclusions, and do not run server/network suites for a purely local CPU question.

## A validation sequence for a compiler patch

1. Build the compiler once the implementation is ready (`cmake --build build`).
2. Run the focused check-mode and run-mode cases for the affected feature.
3. If code generation or optimisation changed, inspect the generated C++ (see [Generated C++ inspection](./10-generated-cpp-inspection.md)).
4. Run requested benchmarks only after correctness, or in the order the task agreed.
5. Run the full suite once before release when required.
6. Report the exact commands and whether each passed, failed, or was not run — "tests pass" without the layer is not a claim.

## Related pages

- [Test your programs](./01-cli-commands/06-test.md)
- [Diagnostics and generated help](./06-diagnostics.md)
- [Generated C++ inspection](./10-generated-cpp-inspection.md)
- [Compiler optimization and guarantees](./03-optimization-pipeline.md)
