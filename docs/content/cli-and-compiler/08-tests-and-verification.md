---
title: Tests and compiler verification
---
Two distinct testing activities must be distinguished:

1. **Testing CP3 programs** — `cp3c test`, which builds and runs project test files and reports pass or fail by exit code. The command, its file discovery, and its output are described in [Test your programs](./01-cli-commands/06-test.md); a short recap follows below.
2. **Testing the compiler itself** — the repository conformance suite, packaging suites, compiler build, and benchmarks. That subject is covered here, for contributors modifying CP3 and for anyone verifying a compiler claim.

The governing principle is as follows: **a test proves only the layer it exercises.** A parser test does not prove that generated C++ compiles. A successful build does not prove runtime output, edge cases, or diagnostics. Each claim must be matched to a test at its own layer, and the verified layers must be stated exactly.

## Testing CP3 programs with `cp3c test`

```sh
cp3c test
cp3c test tests/example.cp3
cp3c test tests/a.cp3 tests/b.cp3
```

With no arguments, `cp3c test` discovers `.cp3` files under `tests/` or `test/` in the project, falling back to root-level `*.test.cp3` files only when neither folder yields files. Files named on the command line always run. Each file is built and run individually; a file that exits `0` has passed. The summary line reports the counts, and the command exits `0` when every file passed, `1` when at least one failed, and `2` when no test files were found. There is no filter flag and no way to pass arguments to the test programs; name files explicitly to select a subset. See [Test your programs](./01-cli-commands/06-test.md) for the full description.

## The conformance runner

From the repository root:

```powershell
python tests/runner/run_tests.py
python tests/runner/run_tests.py --filter typed-arrays --no-bench
python tests/runner/run_tests.py --filter v0-2-5 --no-bench
python tests/runner/run_tests.py --jobs 1 --verbose
python tests/runner/run_tests.py --help
```

These flags belong to this **Python runner** — not to `cp3c`. (`cp3c test` has no filter flag; see the linked lesson.) Confirm the available flags with `--help` in the checkout rather than copying a command from an older report. Use `--filter` to run a subset of cases, `--no-bench` to skip benchmark entries, `--jobs 1` when isolating ordering or intermittent issues, and `--verbose` to show each case. The runner uses the compiler in the build tree unless `--cp3c` names a specific binary.

Read `tests/cases/README.md` before adding a fixture. Do not edit an expected output merely to make a change pass; if the intended semantics have changed, update the expected output deliberately and state the reason the previous expectation was incorrect.

A check-mode case validates source-level behaviour only (parsing, module lookup, type rules, diagnostics); it cannot prove that generated C++ compiles or that the program behaves correctly at run time. A run-mode case builds and executes the program and checks its output and exit status. Match each claim to a case at its own layer, and pin the diagnostic code for error cases where the harness supports it.

Packaging scenarios (build a package, pack it, install it, and consume it from another project) are driven by a separate runner under `tests/cases/legacy/v0.2.5/package-test/`. The suite runs after the language corpus and can be skipped with `--no-package-tests` (see `--help`).

## Compiler build as a separate verification gate

```powershell
cmake --build build
```

A successful compiler build proves that the compiler *compiles and links*; it executes no conformance cases. Building `.cp3` programs uses the `cp3c` commands and is a separate activity (see the [overview](./00-overview.md)).

## Separate performance verification

Performance claims need unchanged benchmark source, a compiler rebuilt with the intended code, verified program output, repeated measurements, and evidence in the generated code for the claimed transformation:

```powershell
python benchmarks/runner/run_benchmark.py --only typed-array-sum --reps 7
```

`--only` selects tasks and `--reps` sets the number of independent trials; run `--help` for the full list. These are runner flags, not `cp3c` flags. Report the median and the variation, not only the best run. Keep benchmark results separate from correctness conclusions.

## A validation sequence for a compiler patch

1. Build the compiler once the implementation is ready (`cmake --build build`).
2. Run the focused check-mode and run-mode cases for the affected feature.
3. If code generation or optimisation changed, inspect the generated C++ (see [Generated C++ inspection](./10-generated-cpp-inspection.md)).
4. Run requested benchmarks only after correctness, or in the order the task agreed.
5. Run the full suite once before release when required.
6. Report the exact commands and whether each passed, failed, or was not run — "tests pass" without the layer is not a claim.

## Related pages

- [Test your programs](./01-cli-commands/06-test.md)
- [Diagnostics](./06-diagnostics.md)
- [Generated C++ inspection](./10-generated-cpp-inspection.md)
- [Compiler optimization and guarantees](/internal-engineering/06-optimization-inventory//)
