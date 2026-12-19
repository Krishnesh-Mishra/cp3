# Kostya Benchmarks: CP3 entries

This integration targets [kostya/benchmarks at 83852b2](https://github.com/kostya/benchmarks/tree/83852b246c4f6342ba676d3f2eabc21c3089ef18), the November 26, 2026 update. CP3 is not listed as an upstream entrant by this patch. No upstream standings or benchmark times are copied here.

## Exact workload inventory

| Workload | Pinned full input and operation | Oracle / CP3 entry |
|---|---|---|
| Base64 | 131,072 ASCII `a` bytes; pre-encode and decode once, then 8,192 complete encodes and 8,192 complete decodes of the same inputs | `aaaa → YWFh` with 1,431,666,688 encoded and 1,073,741,824 decoded bytes accumulated. `base64/cp3` uses the standard Buffer codec. |
| Brainfuck `bench.b` | Pinned unmodified 220-byte program; grow a tape from one cell, interpret one opcode at a time, with complete byte output or optional `QUIET` Fletcher-16 | `brainfuck/cp3`. The exact fixture and independent upstream C output keys are pinned in `upstream.json`. |
| Brainfuck `mandel.b` | Pinned unmodified 11,669-byte Erik Bosman Mandelbrot program; same interpreter. Upstream `make run2` uses verbose output, redirected to `/dev/null` | `brainfuck/cp3`. Same output oracle policy; quiet and verbose are distinct profiles. |
| JSON | Upstream Ruby generator emits 524,288 random coordinate objects inside `coordinates`; read entire file before the phase; parse the whole document and report arithmetic means of `x`, `y`, `z` | `json/cp3` uses public streaming JSON typed callbacks, akin to upstream SAX/pull variants, not a DOM entry. Derive means from the same exact input bytes with Python outside the workload. No fixed expected answer for upstream random data. |
| Matrix multiply | CLI suite input 1,500; normalize to even size as the references do; build two square f64 arrays using `seed/n/n * (i-j) * (i+j)` for seeds 1 and 2; transpose the RHS and multiply all cells in i/j/k order | `matmul/cp3`. Return the center value and check it with an independent direct dot product. CP3 program computes and stores the full product, not just the checked cell. |
| Primes | Atkin sieve through 5,000,000, insert its full list in a decimal trie, traverse the trie for prefix 32338 and enumerate all terminal matches | `primes/cp3`. Independent Eratosthenes prefix oracle outside the workload; actual CP3 implementation performs Atkin and builds the trie. |

The Brainfuck interpreter maps each command to one dispatch and resolves brackets with a jump-target table. There is no loop squashing, staged execution, precomputed answer or fixture-specific branch. It rejects malformed bracket structure and left-of-origin moves outside the official inputs. Verbose mode writes and flushes each byte; quiet mode computes the checksum without printing each byte. JSON validates the complete input structure and projects coordinate fields; it does not materialize ignored nested data in a DOM. The trie uses fixed decimal child slots and visits matches in ascending numeric order. These choices are explicit implementation variants, not a claim of identical runtime internals.

The official references include self-tests and sometimes print timings or language-specific formatting along with values. The CP3 entries output stable oracle values; the verifier checks values, not equivalence to a reference language's formatting. Retain the official byte fixture for Brainfuck.

## Run the checks

Use a CP3 Release compiler and its matching runtime sources on Windows or Linux. The runner builds the available C++, Go, JavaScript and Python peers and checks the same output for each. Select peers with `--language` and repetitions with `--reps`. Examples below are from the repository root:

```sh
python3 benchmarks/industry/cases/kostya/verify.py --cp3c /absolute/path/to/cp3c --cp3-root "$PWD"
```

By default this is **smoke only**: Base64 23 bytes × 11, two short interpreter programs, two JSON coordinate records, an 11×11 request normalized to 10×10, and the primes 100 / prefix 2 check. Building uses isolated disposable projects; `--bin-dir` accepts previously built Release executables. No compiler itself is rebuilt. Use `--case` repeatedly to select cases, `--bf-verbose` to validate stdout bytes, and `--report` to save a new JSON receipt. Each execution is bounded to ten minutes and the combined execution budget is at most 30 minutes. Every selected case must pass its oracle. Build failures/timeouts are errors, never measurements.

For full inputs, obtain a checkout of the pinned upstream commit. The runner checks the official Brainfuck file hashes and the JSON generator hash. Supply the file produced by the upstream JSON generator; it writes random data to `/tmp/1.json`, so use an isolated location or change only its destination. Keep one resulting fixture unchanged for all contenders and keep its SHA-256 with the run receipt. Example:

```sh
python3 benchmarks/industry/cases/kostya/verify.py --mode official \
  --upstream /absolute/path/to/pinned/benchmarks \
  --json-file /absolute/path/to/generated/1.json \
  --cp3c /absolute/path/to/cp3c --cp3-root "$PWD" --report /tmp/kostya-verified.json
```

Use `--bf-verbose` for the upstream default Brainfuck mode; otherwise validation explicitly runs the upstream-defined quiet mode. `--mode official` means **full pinned workload verification**, not release timing or upstream acceptance. The command does not execute third-party programs or contact a local notification service. Brainfuck fixture copies and generated JSON are not vendored; upstream files are read by explicit reference and checked before use.

## Measurement boundary

Upstream `xtime.rb` times between a ready notification (after data load and self-test) and a stop notification; Linux RSS is start RSS plus sampled execution growth, with hardware energy where available. CP3 entries have opt-in `CP3_KOSTYA_PHASE=1` stderr markers at matching phase boundaries. The verifier records its correctness results in `benchmarks/industry/results.md`. Upstream socket timing and energy measurement require a separate measurement harness.

For a comparison, adapt peers and CP3 to the same chosen phase harness, record exact executable/fixture digests, compiler flags and versions, run repeated Release processes under the same host and resources, isolate fixtures and stdout sinks, and check every result. Use median and variation in the declared units. A process-start-to-exit timing or process high-water RSS is not numerically interchangeable with the upstream measurement. Keep official full-input, quiet/verbose, SAX/DOM, and smoke rows separate. Do not compare other-host upstream tables as if run locally.

## Existing CP3 custom cases

| Existing case | Why it remains independent |
|---|---|
| `dsa-string/base64-hex` | Seeded binary input and manual Base64/hex plus checksum; not the upstream repeated library codec. |
| `compute/matrix` | Integer 128×128 full-product/modulo/checksum and a second transpose pass, not upstream f64 inputs or center cell. |
| `compute/sieve` | Eratosthenes-style odd marking, all-primes count and folding checksum; no Atkin sieve or decimal prefix trie. |
| `stdlib/json-parse-large`, `json-roundtrip`, `json-stream-incremental`, `json-schema-validation` | Different payloads, repetitions, APIs or oracles, including no pinned coordinate generator. |
| Brainfuck | No matching released case. Both official programs share the same new generic CP3 interpreter. |

None is an exact replacement for an upstream workload. No existing custom case, result, or historical row is removed or repurposed.

## Licensing

The upstream copyright and MIT terms are retained in [LICENSE.kostya](LICENSE.kostya). The ports are CP3 implementations of the referenced algorithms. The matrix references credit Attractive Chaos (MIT); the Mandelbrot fixture credits Erik Bosman. The verifier deliberately references the unchanged upstream fixtures in a separate checkout rather than redistributing them or generator output. Do not copy measurement tables, vendor binaries, privileged Docker recipes, or third-party dependencies into CP3.
