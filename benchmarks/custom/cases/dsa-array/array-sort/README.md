# Array sort and parallel array sort

Both rows generate 12,000 sentences by shuffling the five words in “India is a Great Country.” Each swap advances the Fibonacci sequence and uses the next term to choose a word. Keeping the terms modulo 60 produces the same swaps as exact Fibonacci integers because 60 is divisible by each shuffle modulus from 2 through 5.

Each entry joins the sentences with spaces, lowercases the text, drops spaces and maps the letters from 1 through 26 into 240,000 integer keys. CP3 uses native `i32` keys and calls `sort((a, b) => a < b)` or `parallelSort((a, b) => a < b)`.

Both rows print the key count and a rolling checksum of the sorted sequence. The expected output is 240,000 keys and checksum 25,016. The runner launches each entry once before recording samples. The recorded wall time includes process startup, text generation, sorting and any worker startup.

```powershell
python benchmarks/custom/runner/run_benchmark.py --only array-sort,array-parallel-sort
```
