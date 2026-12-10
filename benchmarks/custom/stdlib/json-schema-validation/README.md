# json-schema-validation - generate, dynamically parse, and schema-validate 40,000 documents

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
- **cp3**: see the next section. No cp3 omit is declared; the entry is
  attempted like every other row and reports its compile diagnostic.

No entry uses a third-party schema or JSON library; the only parsers are the
standard-library dynamic parsers listed above and the in-entry hand parsers
(Java/C++/Rust), per the case rules.

## cp3 entry (verdict B: honest compile failure)

The cp3 entry is written the natural way, mirroring the other languages: the
schema as a data object in cp3 code, `const doc = JSON.parse(text);` (untyped
dynamic parse), then hand validator logic over `doc`'s fields in the shared
missing → type → enum → range → item-type order.

It does not compile, and that is the expected, honest result for this
workload. Verified standalone with
`build\windows-release\bin\cp3c.exe build src/index.cp3` in the `cp3/`
folder, the complete diagnostic output is:

```text
src/index.cp3:114:3: error: CP3208: syntax error: JSON.parse requires a type argument; use JSON.parse<T>(x)
src/index.cp3:114:1: error: CP3208: JSON.parse requires a type argument; use JSON.parse<T>(x)
```

Why this is structural, not an entry bug:

- Untyped `JSON.parse(text)` has no runtime representation in cp3:
  `src/std/json/include/cp3/std/json.hpp:58` documents that untyped
  `JSON.parse(text)` is not covered (the result is `unknown`, which has no
  runtime representation; codegen reports a type error asking for
  `JSON.parse<T>`).
- `JSON.verify<T>` exists (`src/std/json/sema.cpp:122`), but it is a
  fixed-shape checker against a compile-time type `T`: extra keys are
  ignored, and a missing or mistyped required field makes it return `false`.
  It has no enum, range, item-type, or dynamic schema-as-data rules, and it
  folds every failure to one boolean — it cannot classify
  missing/type/enum/range/item, so it cannot express this workload.
- Redesigning the entry around a typed `interface` + `JSON.parse<T>` /
  `verify<T>` was deliberately not done (verdict B): a typed parse would
  throw (or verify to a single `false`) on the injected defects instead of
  classifying them, and the ranges/enum would still be unexpressible. The
  natural entry is left in place so the suite reports the CP3208 diagnostic
  for the cp3 row.

## Omits

None. All eight languages are declared in `runner.py`
(`cpp, rust, go, js, python, java, cp3, goose`); cp3 is attempted and fails
to build with CP3208 as above, and cpp/rust are present via in-entry hand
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

# cp3 (expected to fail with CP3208, see above)
build/windows-release/bin/cp3c.exe build benchmarks/custom/stdlib/json-schema-validation/cp3/src/index.cp3
```

(on this Windows machine the rustc build needs
`--target x86_64-pc-windows-gnu` when no MSVC `link.exe` is present — the
same fallback `benchlib.py` applies via `rust_target_args()`.)

Rerun the row with the suite when this case is wired into it.
