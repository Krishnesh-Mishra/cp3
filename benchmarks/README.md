# CP3 benchmarks

- [Custom benchmarks](custom/README.md) · [Latest results](custom/results.md)
- [Industry benchmarks](industry/README.md) · [Latest results](industry/results.md)

Both suites have a `cases/` directory, a `runner/` directory and a Markdown
results file. Run the relevant suite from the repository root.

```bash
python benchmarks/custom/runner/run_benchmark.py
python benchmarks/industry/runner/run_benchmark.py
```

Individual industry suites and their dependencies are documented in the industry README.
The documentation site regenerates its benchmark pages from both results files.
