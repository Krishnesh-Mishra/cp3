# Milo Yip Native JSON Benchmark

This directory runs the **original** [nativejson-benchmark] upstream harness
with two registered participants: its pinned RapidJSON reference and the
existing CP3 JSON runtime, labeled `CP3 runtime (C++)`. The harness source,
corpora, conformance vectors, comparators and timing loop are upstream's.
This is separate from CP3's custom JSON benchmarks and their results.

The adapter uses CP3’s private native `json::parseText`, `json::Value` and
`json::stringify`. It does not provide or measure a public untyped CP3
`JSON.parse` API. The upstream pointer-and-length input is adapted to a
CP3-owned string in the measured parse operation. Compact and pretty
serialization operate on the actual parsed CP3 tree; statistics traverse
that same tree and include UTF-8 bytes for strings and keys, as upstream does.

## Run

Use a POSIX host with Python 3.10+, Git and a C++23 compiler. The same
compiler and flags build both participants. Correctness-only modes build
unoptimized; performance mode builds both optimized and rechecks that
exact binary before timing. The pinned RapidJSON header
has one legacy, invalid assignment operator for const members; the launcher
deletes that unused operator in a checksum-verified scratch copy so modern
compilers can build it. This leaves the upstream checkout, parsing,
serialization, comparisons and corpus bytes unchanged.

```sh
git clone https://github.com/miloyip/nativejson-benchmark.git /tmp/nativejson
git -C /tmp/nativejson checkout --detach 478d5727c2a4048e835a29c65adecc7d795360d5
git -C /tmp/nativejson submodule update --init thirdparty/rapidjson

python3 benchmarks/industry/cases/nativejson/run.py --upstream /tmp/nativejson --mode check
```

`check` runs both upstream verification and conformance; `verify` and
`conformance` run those phases individually. All runs create a new scratch
directory, print its path, and save the build command, raw logs, upstream
CSV and a compact `summary.json` when complete. A timeout stops the child
process group and records a non-result; failed or incomplete output never
becomes an estimate. The hard maximum is 600 seconds per launched phase.
No network access is needed by the runner.

`--mode performance` is explicit. It checks correctness first, then uses
upstream’s performance loop. It does not run on mismatched corpus
verification. `--allow-conformance-differences` expressly permits timings
on otherwise verified corpora when separate conformance vectors fail;
the failures and nonzero conformance status remain visible. Separately,
`--allow-binary64-loss` acknowledges known integer precision differences
in the genuine performance corpus (see below). Do not treat that timing
as value-equivalent, all-cases conformance, or a universal performance claim.

### Public typed projection on Windows and Linux

```sh
python3 benchmarks/industry/cases/nativejson/smoke.py --upstream /tmp/nativejson --cp3c /path/to/cp3c
```

This runs an actual CP3 program using the public
`JSON.parser<f64[]>` path `$.features.*.geometry.coordinates.*.*` on the
same Canada bytes. A separate Python reader checks the position count and
both sums of fixed-point coordinates (truncate each coordinate times
10,000). The executable shape-checks every selected pair; it does not
materialize the arbitrary document. The Windows and Linux runner compares CP3, C++, Go, JavaScript and Python against the same projection oracle. It records elapsed time and available process memory separately from the upstream DOM conformance results.

## Coverage

| Upstream group | Executed cases and gates |
| --- | --- |
| Verify | All three exact performance documents, with the original RapidJSON-oracle DOM statistics and serialize/reparse checks |
| Parse validation | 3 `pass` + 31 `fail` tests from JSON_checker; upstream excludes `fail01` (root scalars) and `fail18` (depth policy) |
| Parse Double | 66 upstream vectors; exact binary64 result comparison |
| Parse String | 9 upstream decoded-string vectors |
| Roundtrip | 27 condensed inputs; original upstream comparison against each input |
| DOM performance | Parse, Stringify, Prettify and Statistics on Canada, CITM Catalog and Twitter |
| SAX and code size | Unsupported: no substitute that builds a DOM, and no code-size row for the multi-operation binary |
| Memory | Allocation hooks are disabled; the runner makes no allocation-count, live heap or RSS claim |

Those are case counts, not a promise that every test passes. CP3’s internal
numbers are binary64; the upstream verification compares structure/statistics,
and the separate conformance cases—not a blanket guarantee about arbitrary
large-number round trips. The launcher independently counts original
integer tokens that binary64 cannot represent exactly: Canada 0/46,
CITM Catalog 0/14,392, Twitter **172/2,108**. The original CSV retains exact
case outcomes; this separate audit explains why matching corpus statistics
alone does not show Twitter value parity.

## Provenance and rights

- [Suite and data inventory][nativejson-benchmark] at commit
  `478d5727c2a4048e835a29c65adecc7d795360d5`. The official reference comes
  from its gitlink `f54b0e47a08782a6131cc3d60f94d038fa6e0a51`.
  `upstream.json` pins exact bytes of used sources and all data files,
  including the two excluded checker inputs. The source trees are not modified.
- The [suite's MIT software and documentation license][license] does not
  independently establish distribution rights for every externally
  sourced fixture. Canada is a GeoJSON border document attributed by
  upstream to [Mateusz Łoskot's benchmark][canada]; CITM Catalog is attributed
  to [Richard Hightower's parser benchmark][citm]; Twitter is a historical
  public-timeline search snapshot, with no independent corpus grant
  identified in the pinned suite. The checker inputs are attributed to
  [JSON.org JSON_checker][checker]. The 27 other inputs come from the
  pinned suite’s roundtrip directory. No original corpus, license text,
  or third-party source is copied into CP3. The runner uses the caller's
  pinned local copy only, inside isolated scratch.

[nativejson-benchmark]: https://github.com/miloyip/nativejson-benchmark/tree/478d5727c2a4048e835a29c65adecc7d795360d5
[license]: https://github.com/miloyip/nativejson-benchmark/blob/478d5727c2a4048e835a29c65adecc7d795360d5/LICENSE
[canada]: https://github.com/mloskot/json_benchmark/blob/master/data/canada.json
[citm]: https://github.com/RichardHightower/json-parsers-benchmark/blob/master/data/citm_catalog.json
[checker]: https://www.json.org/JSON_checker/

## Observed correctness baseline (Linux x86-64, Clang 19.1.7)

Both participants reported OK in the original verification phase on all
three corpora. The public Canada projection separately matched its
reference byte-for-byte: `55563`, `-49576383293`, `36921072423`.

| Conformance group | CP3 native runtime | Pinned RapidJSON default |
| --- | ---: | ---: |
| Parse validation | 31/34 | 34/34 |
| Parse Double | 66/66 | 47/66 |
| Parse String | 9/9 | 9/9 |
| Roundtrip | 20/27 | 27/27 |

CP3 rejects neither the leading-zero integer test `fail13` nor the raw
control-character tests `fail25` and `fail27`. CP3 compact serialization
did not match the upstream comparison for round trips 13, 14, 18, 19,
20, 21 and 27. These failures are retained. RapidJSON here is the nativejson
reference's **default** configuration at the old pinned revision, not its
full-precision configuration or a modern library ranking. No performance
run or memory result was produced by this correctness baseline.
