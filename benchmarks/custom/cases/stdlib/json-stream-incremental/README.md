# json-stream-incremental - incremental JSON array scan in 64-byte fragments

Every entry builds the same compact JSON array text in memory, then feeds it
to an incremental scanner in `FRAG`-byte fragments. Records are folded as
they complete; no entry accumulates all fragments and parses at the end (the
whole array text is built once up front, as in `json-parse-large`, but the
parse itself consumes fragments incrementally and each record is extracted
the moment its closing brace arrives).

## Workload

Constants, identical in every entry:

```text
RECORDS = 120000
FRAG    = 64
MOD     = 1000003
```

Record `N` (for `N = 0 .. RECORDS-1`) is exactly this compact text, with
`score = (N * 29) % 100000`:

```text
{"id":N,"score":(N*29)%100000,"name":"item-N","tags":["a","bb"]}
```

The top-level text is `"[" + records.join(",") + "]"` with no whitespace
anywhere, exactly `7804373` bytes, so feeding it in 64-byte fragments is
`121944` writes (the last one 21 bytes) and fragment boundaries fall
mid-string, mid-number and across record separators.

For each completed record, in order:

```text
h = (h * 31 + id + score + len(name) + len("a") + len("bb")) % MOD
count += 1
```

`h` and `count` start at `0`. The extracted values are therefore
`id = N`, `score = (N * 29) % 100000`, `len(name) = len("item-N")` and tag
lengths `1` and `2` for every record.

One line, two comma-separated integers (`h,count`):

```text
647211,120000
```

`647211` is derived mechanically from the fold above over `N = 0..119999`;
`120000` is `RECORDS`.

## Scanner specification (hand-written entries)

Every non-cp3 entry implements this exact state machine, fed fragment by
fragment. State: `depth`, `in_str`, `esc` (previous in-string byte was a
backslash), `in_rec`, and the record buffer `rec`. All state persists across
fragment boundaries, so a split mid-string, mid-escape or mid-number needs
no special case.

```text
depth = 0; in_str = false; esc = false; in_rec = false; rec = empty
for each fragment (64 bytes, last may be short):
  for each byte/char c in fragment, in order:
    if in_rec: append c to rec
    if in_str:
      if esc:            esc = false
      elif c == '\':     esc = true
      elif c == '"':     in_str = false
    else:
      if c == '"':       in_str = true; esc = false
      elif c == '{':
        if depth == 1 and not in_rec: in_rec = true; rec = [c]
        depth += 1
      elif c == '[':     depth += 1
      elif c == '}':
        depth -= 1
        if in_rec and depth == 1:
          fold(rec); count += 1; in_rec = false; rec = empty
      elif c == ']':     depth -= 1
```

Reading it: the outer `[` brings `depth` to 1; a `{` seen at depth 1 (not in
a string) starts an array-element record; braces/brackets inside strings
never move `depth`; the `}` that brings `depth` back to 1 completes the
record and triggers the fold of the buffered record substring. The `rec = [c]`
on record start replaces the empty buffer (the `if in_rec` append above did
not fire for this byte), and the closing `}` was already appended before the
depth check, so `rec` is the complete record text.

## Field extraction from one completed record

The extracted values are identical everywhere; only the mechanism differs:

- **js / python / go**: the completed record substring is parsed with the
  language's standard-library JSON parser (`JSON.parse`, `json.loads`,
  `encoding/json` into a struct) and `id`, `score`, `name` and `tags` are
  read from the resulting value.
- **cpp / rust / java / goose**: no JSON library is used. The completed
  record is searched for the fixed patterns and the values read directly:
  `id` is the unsigned integer after `"id":`, `score` the unsigned integer
  after `"score":`, `len(name)` the distance from after `"name":"` to the
  next `"`, and the tag-length sum scans the quoted strings after
  `"tags":[` up to `]`. (Goose uses its stdlib byte `find` for the pattern
  search and the same integer/length reads; the scan itself is the shared
  state machine above.)

## cp3 entry

The cp3 entry uses the native streaming surface instead of the hand scanner:

```cp3
interface Rec {
  id: i64;
  score: i64;
  name: string;
  tags: string[];
}
const parser = JSON.parser<Rec>("$.*", (row) => { /* fold row */ });
// feed TEXT in 64-byte writes, then parser.end()
```

`"$.*"` selects the elements of the top-level array; the handler is invoked
synchronously for each element as its text completes inside `write(...)`,
before the remaining fragments are fed. That native scanner (container
stack, string/escape/number states, slice capture, then the same typed
conversion `JSON.parse<T>` uses) is the measured surface difference against
the hand-written scanners.

## Language notes

- cpp: hand scanner + hand field extraction (no JSON in the C++ standard
  library); `std::string` record buffer reused across records.
- rust: hand scanner over the text bytes + hand field extraction on the
  record bytes (no JSON in Rust `std`); record `Vec<u8>` reused.
- go: hand scanner + `encoding/json` parse of each single record only.
- js: hand scanner over string fragments + `JSON.parse` of each single
  record only.
- python: hand scanner over string fragments + `json.loads` of each single
  record only; plain locals/lists, no `__slots__` or helper classes.
- java: hand scanner + hand field extraction (no JSON parser in the JDK
  standard library, as in the existing JSON rows).
- goose: hand scanner over a `u8` byte buffer + hand field extraction with
  stdlib `find`; output via `write_stdout` from the imported `os` module.
- cp3: native `JSON.parser<Rec>("$.*", handler)`, 64-byte `write(...)`
  fragments, then `end()`.

No third-party libraries anywhere; where a stdlib parser is used it only
ever sees one completed record, never the whole text.

## Omits

None. All eight languages (cpp, rust, go, js, python, java, cp3, goose)
have an entry; the runner `omit` map is empty.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O2 -o json-stream-incremental.exe main.cpp
./json-stream-incremental.exe

# rust
rustc -O -o json-stream-incremental.exe main.rs
./json-stream-incremental.exe

# go
go build -o json-stream-incremental.exe main.go
./json-stream-incremental.exe

# js
node main.mjs

# python
python main.py

# java
javac -d . Main.java
java Main

# goose
<runner>/goose/goose.exe build -o json-stream-incremental.exe main.goose
./json-stream-incremental.exe

# cp3 (from the repo root; compiler at build/windows-release/bin/cp3c.exe)
cd benchmarks/custom/cases/stdlib/json-stream-incremental/cp3
./cp3dev compiler -- build benchmarks/custom/cases/stdlib/json-stream-incremental/cp3/src/index.cp3
./.cp3/out/index.exe
```

Rerun the row through the suite with
`./cp3dev bench custom --only json-stream-incremental`
(where the suite's task registry includes this case).
