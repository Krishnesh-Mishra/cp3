# json-file-startup

Each fresh process synchronously reads the shared 34-line `sample.json` into text, parses the full document, and prints the parsed value as compact JSON. The suite checks stdout against the fixture serialized to compact JSON.

The reported wall time runs from process launch to exit, including runtime initialization, the file read, parse, serialization, and stdout. Each sample launches a new process. The OS can cache the fixture between samples.

C++ uses vendored Glaze (C++23), Rust uses serde_json, and Java uses Jackson. CP3 parses into typed records. The other implementations read into general-purpose JSON values using their standard JSON and filesystem APIs.

```powershell
python benchmarks/custom/runner/run_benchmark.py --only stdlib/json-file-startup --reps 15
```

See [results.md](../../../results.md) for the latest recorded run.
