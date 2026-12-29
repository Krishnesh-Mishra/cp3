# Computer Language Benchmarks Game

These standalone workloads follow the ten task families on the [official 25.03 index](https://benchmarksgame-team.pages.debian.net/benchmarksgame/). The [official task descriptions](manifest.json) define the workload, small check input, and larger suggested parameters. This project is not endorsed by upstream. A local check is not an upstream submission, result, ranking, or performance comparison.

| Current task | Official small check | Larger parameter from description |
| --- | ---: | ---: |
| binary-trees | depth 10 | depth 21 |
| fannkuch-redux | n = 7 | n = 12 |
| n-body | 1,000 steps | 50,000,000 steps |
| spectral-norm | n = 100 | n = 5,500 |
| mandelbrot | 200 × 200 | 16,000 × 16,000 |
| pidigits | 30 digits | 10,000 digits |
| fasta | n = 1,000 | n = 25,000,000 |
| k-nucleotide | official FASTA stdin | FASTA generated at n = 25,000,000 |
| reverse-complement | official FASTA stdin | FASTA generated at n = 25,000,000 |
| regex-redux | official FASTA stdin | FASTA generated at n = 5,000,000 |

All ten present-day CP3 ports pass the official small input/output checks byte-for-byte on Linux using CP3 v0.4.1. The manifest records the compiler, source, and observed output hashes. These checks do not establish performance or successful execution at every larger size. Same-named custom cases elsewhere sometimes generate synthetic data or emit different checksums. They are not treated as these official cases, and their files and result history are unchanged. The [pinned Debian Alioth archive](https://salsa.debian.org/benchmarksgame-team/archive-alioth-benchmarksgame/-/tree/ec9e748193825c3572a627b7c6a43ac9e885c5bd) lists 15 Benchmarks Game and 67 Shootout task directories, excluding support directories. The manifest names every directory in both pinned trees and separates present-day family keys from archive-only keys. These are archived directory inventories, not counts of unique historical tasks or runnable historical CP3 ports. The separate n-body in-process variant is not an eleventh ordinary current task.

## Run an official small check

On Windows or Linux, use an already built CP3 compiler and its matching runtime source root. The runner builds the selected CP3, C++, Go, Rust, JavaScript and Python entries in a fresh scratch directory. Rust uses optimized builds with rustc. Pi digits and Regex Redux also require Cargo and the dependencies pinned in their lockfiles. Use `--language` to choose entrants and `--reps` for repeated measurements. The runner records each completed correctness check in the industry results file; generated programs and raw receipts stay in the selected scratch directory. Use foreground console/stdin/stdout rather than hidden checksum substitutes. Exit status and stderr are checked; binary/byte output is compared exactly except for the upstream absolute 1e-8 numeric tolerance for the two n-body energy lines, which also must retain the prescribed output shape.

```sh
./cp3dev bench industry -- benchmarks-game --list
./cp3dev bench industry -- benchmarks-game --case binary-trees --case n-body \
  --cp3c /path/to/cp3c --cp3-root /path/to/matching/cp3 \
  --work /path/to/new/scratch --fixtures /path/to/official-cache --fetch-small
```

Use `--fetch-small` only to download the manifest's official Debian-hosted files. Stored or fetched inputs and oracles must match their pinned SHA-256 and length; no third-party code is downloaded. For offline runs, prepopulate the cache with those same files and omit `--fetch-small`. Small success verifies only the official small case. Explicit `--profile performance` is a separate larger correctness check and requires a separately obtained expected output file and its hash (plus independently obtained canonical FASTA stdin and hash where needed); the program's own output is never its oracle. Every case includes setup/build and is bounded by the specified timeout, at most 600 seconds. A partial/timed-out case is a failed check, not a result. Binary Trees also matches the locally derived depth-21 oracle (a full tree of depth d has 2^(d+1)−1 nodes; apply the published iteration counts). That is a larger correctness check only, not an official observed reference or timing result.

## Attribution

Task definitions, published data/constants, reference input/output filenames and the common method come from The Computer Language Benchmarks Game (Brent Fulgham and Isaac Gouy; individual credits on the official pages). See the [upstream Revised BSD notice and license](https://benchmarksgame-team.pages.debian.net/benchmarksgame/license.html) for upstream material. This suite links to official fixtures rather than vendoring them or lifting contributed language implementations. The repository's original ports and launcher follow its own license. The upstream measurement protocol uses BenchExec and separate hardware/environment controls; this functional runner does not reproduce it.
