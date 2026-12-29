# CP3 benchmarks

- [Custom benchmarks](custom/README.md) · [Latest results](custom/results.md)
- [Industry benchmarks](industry/README.md) · [Latest results](industry/results.md)

Run commands from the repository root. In PowerShell use `.\cp3dev.cmd` in
place of `./cp3dev`. Open the launcher without arguments to browse cases.

```sh
./cp3dev bench custom --list
./cp3dev bench custom --only hello-world --local --reps 3
./cp3dev bench industry --list
./cp3dev bench industry --only kostya/base64 --local
./cp3dev bench standalone --list
./cp3dev results custom hello-world
./cp3dev results runs
```

Use `--local` for practice runs. By default the suites can refresh tracked
Markdown tables used by the documentation site. Inspect a local receipt with
`./cp3dev results runs RUN_ID`. Use `./cp3dev bench custom -- --help` to
see all suite options. Individual industry suites document their prerequisites.

Keep each custom case's `runner.py` beside its inputs and README under
`cases/<category>/<case>/`. Discovery supplies the CLI and wizard automatically.
Shared runners, tools and upstream adapters live under `scripts/benchmarks/`.
See the [developer guide](../docs/BUILD.md) for more examples.
