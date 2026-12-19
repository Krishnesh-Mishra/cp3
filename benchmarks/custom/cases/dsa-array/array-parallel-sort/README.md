# Parallel array sort

This row uses the same input and checksum as [array-sort](../array-sort/README.md), with a dedicated per-language entry in this folder for each language (cp3, C++, Rust, Go, Java, JavaScript, Python and Goose). Each entry parallel-sorts the same 240,000 integer keys: cp3 calls `parallelSort()`, and the other entries sort the two halves concurrently and merge them.

Both rows print the key count and a rolling checksum of the sorted sequence. The expected output is 240,000 keys and checksum 25,016. The runner launches each entry once before recording samples. The recorded wall time includes process startup, text generation, sorting and any worker startup.

```powershell
python benchmarks/custom/runner/run_benchmark.py --only array-parallel-sort
```
