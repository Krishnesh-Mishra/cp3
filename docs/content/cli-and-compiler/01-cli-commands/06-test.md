---
title: Test your programs
---
`cp3c test` runs the project test files. It builds each file as a program, runs it, counts passes and failures, and reports the result. A test file is a CP3 program whose behaviour — output, or exit with a non-zero code — indicates pass or fail. There is no assertion library; a test that completes with exit code `0` has passed.

This lesson concerns testing CP3 programs. Testing the **compiler itself** uses separate test suites; see [Tests and verification](../08-tests-and-verification.md).

## Examples

```sh
cp3c test
cp3c test tests/example.cp3
cp3c test tests/a.cp3 tests/b.cp3
cp3c test --verbose tests/example.cp3
```

Each test file is built and run individually, so a failure in one file does not prevent the remaining files from running.

## File selection

**Explicit files** named on the command line always run, in the order given.

**With no arguments**, discovery works from the project root (the nearest `package.json` searching upward from the current directory):

1. Every `.cp3` file under `tests/`, recursively;
2. Every `.cp3` file under `test/`, recursively;
3. **Only if steps 1–2 found nothing:** `*.test.cp3` files directly in the project root (not subfolders).

Results are sorted and de-duplicated. The `only if` condition in step 3 is significant: if files exist in `tests/`, root-level `*.test.cp3` files are *not* added. Name files explicitly to run both sets.

If nothing is found at all, the command prints where it looked, suggests passing files explicitly, and exits `2`.

## Package projects

Inside a `"type": "package"` project, each test file is still built as a runnable application importing the package entry, rather than being packed. Library authors therefore test in the same manner as application authors. A separate application project is not required to test a package.

## Flags

`test` honours the shared build flags for each file it builds — profiles (`--release`/`--incremental`/`--debug`), `--verbose`, `--toolchain`, `--max-memory`, `--show-runtime` — because each test file goes through the normal build pipeline (`run` semantics). It adds no flag of its own: there is no filter flag, no `--watch`, and no way to pass arguments to the test programs through `cp3c test`. To select a subset, name the files explicitly.

## Output and exit behaviour

- Each failing file prints `test failed: <file> (exit <n>)` to standard error, where `<n>` is that file's build-or-run exit code.
- At the end, one summary line prints to standard error:

```text
cp3c: 3 passed, 1 failed (4 total)
```

- Exit `0` when every file passed; exit `1` when at least one failed (a failed *build* counts as a failed test, with the build's diagnostics printed).
- Exit `2` when no test files were found.

The test program's own output appears on the terminal as it runs, interleaved per file.

## Writing a test file

Keep the contract minimal: compute, compare, and exit non-zero (for example by throwing) when the result differs from the expected value. Print a label before each check so that a failure identifies the failing case.

```ts
import console from "std/console";

function add(a: number, b: number): number {
  return a + b;
}

if (add(2, 3) !== 5) {
  throw new Error("add(2, 3) should be 5");
}
console.log("add ok");
```

## Common pitfalls

- **Expecting a test framework.** `cp3c test` provides none: pass is exit `0`; any other exit is a failure. That contract constitutes the complete design.
- **Placing tests only in root `*.test.cp3` files while also using `tests/`.** Discovery step 3 is omitted when a `tests/` or `test/` folder produced files (see above).
- **Relying on exit `0` from the summary line alone.** Per-file output must be read; a test may print an error message and still exit `0`.
- **Confusing this command with the compiler conformance suite.** `python tests/runner/run_tests.py` tests CP3 itself, with different files and flags. See [Tests and verification](../08-tests-and-verification.md).

## One build per file

Because each test file is built through the full pipeline independently, `cp3c test` exercises code generation and linking for every file. This provides stronger evidence than `check`, at higher cost. For type feedback during test development, use `cp3c check <file>`; reserve `cp3c test` for the complete build and execution pass.
