---
title: "json-schema-validation"
description: "Every entry generates the same 40,000 documents as JSON text, parses each one into a dynamic value (map/list/scalar tree), validates it against the same schema-as-data..."
---
Every entry generates the same 40,000 documents as JSON **text**, parses each
one into a dynamic value (map/list/scalar tree), validates it against the same
**schema-as-data** structure defined in code, and prints six comma-joined
counts in one fixed order:

```text
valid,missing,type,enum,range,item
35232,937,923,994,966,948
```

`benchmarks/runner/benchlib.py:compute_case_main` gates every runnable entry
against that exact string; the counts sum to 40,000.

## Valid document shape

For doc index `i` (`0 <= i < 40000`, `DOCS = 40000`):

```json
{"id":I,"name":NAME,"score":S,"tags":[...],"profile":{"age":A,"active":true}}
```

- `I = i`
- `NAME = ["alpha","beta","gamma","delta"][i % 4]`
- `S = (i * 29) % 100000`
- `tags = ["t" + (i % 10), "x"]` (both strings)
- `A = 18 + (i % 60)`

The text is compact JSON (no spaces), keys always in the order
`id,name,score,tags,profile` and inside `profile`: `age,active`.

## Schema as data

The same structure is defined in every entry (a list of field specs; the
`profile` spec carries nested field specs). Field order below is the check
order within each failure class.

| # | path | required | type | extra rules |
|---|------|----------|------|-------------|
| 0 | `id` | yes | integer | `0..1000000` |
| 1 | `name` | yes | string | enum `alpha,beta,gamma,delta` |
| 2 | `score` | yes | integer | `0..100000` |
| 3 | `tags` | yes | array | every item a string |
| 4 | `profile` | yes | object | nested fields below |
| 5 | `profile.age` | yes | integer | `0..120` |
| 6 | `profile.active` | yes | boolean | — |

Every field is required. "Integer" means a JSON number with an integral value
(Python `type(v) is int`, JS `Number.isInteger`, Go a `float64` equal to its
truncation, and in the hand parsers an integer token — a token with a fraction
or exponent parses as a floating value and must still be integral).

## Defect injection (deterministic, ~12%)

A separate LCG32 stream drives injection, independent of the doc formulas:

```text
state = 305419896                          (seed, 0x12345678)
next(): state = (state * 1664525 + 1013904223) mod 2^32; return state
```

Per doc, in index order:

1. Draw `r = next()`. If `r % 100 < 12`, the doc is defective and a second
   draw picks the class `c = next() % 5`; otherwise the doc is valid as
   generated. (The second draw happens only for defective docs.)
2. Exactly one defect from class `c` is injected into the otherwise-valid text:

| class | name | injection |
|-------|------|-----------|
| 0 | missing | Omit one required field, rotating by doc index over `[id, name, score, tags, profile.age]` (`i % 5`). Omitting `profile.age` keeps `profile` with only `active`. |
| 1 | type | Replace one integer field with the JSON string `"bad"`, rotating by doc index over `[id, score, profile.age]` (`i % 3`). |
| 2 | enum | `name = "omega"`. |
| 3 | range | If `i % 2 == 0`, `score = 100001`; else `profile.age = 121`. |
| 4 | item-type | `tags[0] = 7` (a JSON number); `tags = [7, "x"]`. |

## Validator check order (classify first failure only)

The validator interprets the schema-as-data structure in five global phases.
**Class priority beats field position across phases**; within a phase, fields
are checked in the flattened order `id, name, score, tags, profile,
profile.age, profile.active` (nested profile fields immediately after
`profile` itself).

1. **missing** — first required field (in the flattened order) absent from
   its parent object. Nested fields are only reached when `profile` is
   present (a missing `profile` already returns here).
2. **type** — first field whose value is not its declared type (`profile`
   must be an object before `profile.age`/`profile.active` are checked).
3. **enum** — `name` not in `alpha,beta,gamma,delta`.
4. **range** — first ranged integer field out of range, in field order
   (`id`, then `score`, then `profile.age`).
5. **item-type** — first `tags` element that is not a string.

If no phase fails, the doc is **valid**. Only the first failure is counted.
Because exactly one defect is injected per defective doc, the expected
classification of a defective doc is its injected class; the phase order
above is what makes that true (e.g. a missing `score` is `missing`, never
`type`).

## Expected counts and oracle derivation

`DOCS = 40000` (kept: the slowest verified entry, goose/python, runs in
about a second; nothing approaches the ~20 s/run adjustment threshold).

The expected output was derived independently of every entry by simulating
only the injection stream (seed, draws, and class picks) — no JSON is built
or parsed in the oracle:

```text
valid=35232  missing=937  type=923  enum=994  range=966  item=948   (sum 40000)
```

All seven runnable entries reproduce this string exactly (see the
verification table in the authoring report; `python`, `node`, `go`, `java`,
`g++` C++, `rustc` Rust and vendored `goose` were each built and run
standalone). The class counts are just the LCG stream's outcomes:
35,232 docs drew `r % 100 >= 12`, and the 4,768 defective docs split
937/923/994/966/948 across the second draw's `% 5`.

## Language mechanisms

- **python**: plain objects (`dict`/`list`/`str`/`int`/`bool`, no
  `__slots__`), `json.loads` per doc; the schema is a list of dicts and the
  validator flattens it (recursing into `profile`) and walks the five phases.
- **js**: `JSON.parse` per doc; same schema-as-data object and phase walk.
- **go**: `encoding/json` into `map[string]any` (numbers arrive as `float64`);
  the schema is a `[]FieldSpec` with a recursive `Fields` slice, flattened
  the same way.
- **java**: no JSON in the JDK standard library. The entry carries a minimal
  hand-rolled recursive-descent dynamic parser producing
  `Map`/`List`/`String`/`Boolean`/`Long`/`Double`/`null` (integer tokens →
  `Long`, fraction/exponent tokens → `Double`), copy-adapted in-entry from
  the `json-parse-large` Java precedent parser and specialised here to a
  dynamic tree. The schema is a `List<FieldSpec>`.
- **cpp**: no JSON in the C++ standard library. The entry carries its own
  minimal hand-rolled dynamic parser producing a `Value` tree
  (`Null/Bool/Int/Double/String/Array/Object`, objects as key/value pairs),
  same design as the Java entry. Schema is a `vector<FieldSpec>`.
- **rust**: no JSON in Rust std. The entry carries its own minimal
  hand-rolled dynamic parser producing a `Value` enum tree
  (`Null/Bool/Int/Float/Str/Arr/Obj`), same design as the Java entry.
  Schema is a `Vec<FieldSpec>`.
- **goose**: the vendored goose stdlib JSON parser
  (`benchmarks/runner/goose/stdlib/json.goose`) parses each text into its
  document `Node` pool; the validator walks it with `json::member`,
  `json::as_i64`/`json::as_string`/`json::as_bool` and the node
  `first`/`next` sibling chain for `tags` items. The schema is a flattened
  parallel-array table (names, types, min/max, range flags) in field order,
  with fields 5–6 resolved through `profile`. Palpable goose constraint:
  the parser pool holds views into the text buffer, so each doc builds its
  text, pool, and decoded buffer fresh (goose forbids shrinking the text
  while a pool built from it is in scope).
- **cp3**: typed-interface validator (see the next section): strict
  `JSON.parse<Payload>` plus required-key/`TagsReq` probes to classify
  defects, since cp3 JSON is typed-first by design.

No entry uses a third-party schema or JSON library; the only parsers are the
standard-library dynamic parsers listed above and the in-entry hand parsers
(Java/C++/Rust), per the case rules.

## cp3 entry (typed interfaces by design)

Cp3's JSON surface is typed-first: untyped `JSON.parse(text)` is rejected
by design (the result is `unknown`, which has no runtime representation;
`src/std/json/include/cp3/std/json.hpp:58` — the CP3208 diagnostic for
that spelling is correct cp3 usage, not a compiler bug). The cp3 entry
therefore validates through typed interfaces, following the same
generated documents, defect classes and counts as every other entry:

- Strict `JSON.parse<Payload>(text)` (required fields, nested `Profile`,
  `tags: string[]`) proves every required field present and correctly
  typed, tags items included; enum/range checks then run on the typed
  values. Optional-field interfaces (`field?: T`, `T | undefined`) are
  rejected by the shipped `JSON.parse<T>` checker (CP3401: plain records
  only), so presence is not probed that way.
- On strict-parse failure the defect is missing, type or item.
  Required-key presence in the fixed compact generated text (`"id":`,
  `"name":`, `"score":`, `"tags":`, `"profile":`, `"age":`, `"active":`)
  separates missing from type; a `TagsReq` (`tags: string[]`) probe that
  still throws separates item-type from type. Generated docs carry
  exactly one defect, so this classification is exact for the workload
  (verified full-scale against the oracle counts).
- `JSON.verify<T>` (`src/std/json/sema.cpp:122`) is the same fixed-shape
  checker folded to one boolean (extra keys ignored); the entry needs
  per-class counts, so it uses parse success/failure plus probes rather
  than verify alone.

## Omits

None. All eight languages are declared in `runner.py`
(`cpp, rust, go, js, python, java, cp3, goose`); cp3 is present via the
typed-interface entry above, and cpp/rust are present via in-entry hand
parsers rather than omitted for lack of a stdlib JSON parser.

## Run one by hand

From each language's folder:

```bash
# python
python main.py

# js
node main.mjs

# go
go build -o json-schema-validation.exe main.go
./json-schema-validation.exe

# java
javac -d . Main.java
java Main

# cpp
g++ -std=c++20 -O2 -o json-schema-validation.exe main.cpp
./json-schema-validation.exe

# rust
rustc -O -o json-schema-validation.exe main.rs
./json-schema-validation.exe

# goose
benchmarks/runner/goose/goose.exe build -o json-schema-validation.exe main.goose
./json-schema-validation.exe

# cp3 (from the cp3/ folder: build, then run .cp3/out/index.exe;
# see the cp3 section above)
```

(on this Windows machine the rustc build needs
`--target x86_64-pc-windows-gnu` when no MSVC `link.exe` is present — the
same fallback `benchlib.py` applies via `rust_target_args()`.)

Rerun the row with the suite when this case is wired into it.

## Results

_Updated 2026-12-10T11:16:23 by `python benchmarks/runner/run_benchmark.py --only json-schema-validation --reps 1`._

```text
  * json-schema-validation  expected = 35232,937,923,994,966,948 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  goose       297.4    297.4   297.4    -  1.54x faster      4.9      103
  rust        308.0    308.0   308.0    -  1.49x faster      4.8      861
  js          354.8    354.8   354.8    -  1.29x faster     62.7        -
  cp3         459.0    459.0   459.0    -      baseline      7.3      892
  go          501.9    501.9   501.9    -  1.09x slower     18.8     2168
  cpp         810.2    810.2   810.2    -  1.77x slower      4.8      107
  java       1288.1   1288.1  1288.1    -  2.81x slower    147.7        7
  python     1916.6   1916.6  1916.6    -  4.18x slower     13.1        -
    +  output verified: 8/8 match oracle '35232,937,923,994,966,948'

gate: BIG WARN (fix this): json-schema-validation: cp3 459 ms is 1.49x rust (308 ms), tripwire 1.20x
gate: BIG WARN (fix this): json-schema-validation: cp3 459 ms is 1.29x js (355 ms), tripwire 1.00x
```
