# Adding CP3 tests

Start in [tests/areas](../tests/areas/). Find the closest case and read its
input and expected output together. Cover every relevant behavior while
keeping the number of compiler runs small.

## Executable features

Use the [string suite](../tests/areas/executions/cases/string/main.cp3) as
a model. Each runnable case pays the cost of compiling and starting a program.

1. Extend the closest check function. For another substring boundary, add
   a call in [substring.cp3](../tests/areas/executions/cases/string/methods/substring.cp3).
2. For a distinct operation in the same suite, export a named check from
   `methods/`. Import and call it from the existing `main.cp3` with a label
   like the neighboring checks. Log deterministic results in the function.
3. Update `output.json` with the expected stdout in call order and check the
   exit code. Derive expectations from the intended behavior before running.
   There is no need to retest imports, exports or logging in every method.

Create a new case with its own `main.cp3` only for a separate feature group
or when independent execution is necessary. Follow a sibling's package and
output files. Group related checks behind that entry point.

## Expected stdout

Choose one format per case. Keep lines in execution order, even when the
functions come from nested folders.

- Use a string for empty output or exact text without a final newline.
- Use `["first", "", "last"]` for ordinary output with a blank line.
- Use named sections for suites that print a label before each check.
  The runner expects the name itself on a line. Do not repeat it in `lines`.

```json
{
  "mode": "run",
  "stdout": [
    { "name": "string.substring", "lines": ["world", "hello"] },
    { "name": "string.includes", "lines": ["true", "false"] }
  ],
  "exitCode": 0
}
```

Each array line gets a trailing newline. Preserve spaces and quote all
values, including numbers and booleans. Use one value per row for long lists.

## Diagnostics

Under `tests/areas/errors/cases/<topic>/`, give each independent failure a
descriptive folder like [string-starts-with-rejects-number](../tests/areas/errors/cases/string/string-starts-with-rejects-number/).
Keep `main.cp3` small so another failure cannot mask the intended diagnostic.
Match the sibling's `output.json` mode, exit code, location, diagnostic code
and message fragment to the expected failure.

## Optimizations and verification

Exercise inputs that qualify for the optimization and inputs just outside
its bounds that take the fallback. Check observable results, including
side effects or errors where relevant. For an ASCII string optimization,
for example, include empty strings, matches at the end and non-ASCII text.

Confirm discovery and run the affected cases from the repository root.
Replace the filters with your case names.

```powershell
.\cp3dev.cmd test executions --list-cases
.\cp3dev.cmd test executions --filter string
.\cp3dev.cmd test errors --filter string-starts-with-rejects-number
```
