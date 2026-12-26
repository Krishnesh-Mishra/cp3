# Type modes — v0.3.0 contract

> **Superseded in v0.4.0.** CP3 is native-only in every project: the
> `typeSystem` manifest field is retired (any value is an error), there is
> no typescript mode, and the `Number` facade plus the `parseInt` /
> `parseFloat` globals are removed in favour of `parseTo<T>`. The current
> rules live in
> [`docs/content/language/04-numbers/02-native-fixed-width-types.md`](../content/language/04-numbers/02-native-fixed-width-types.md)
> and the [v0.4.0 release notes](../content/releases/v0.4.0.md). This file
> is kept as the v0.3.0 design record only; statements below describing
> either mode as available no longer hold.

Status: **DRAFT — Phase 0, pending lead approval.**
This document is the single contract for the v0.3.0 work split (Agent A: `src/**`,
Agent B: `tests/**` + `benchmarks/**` + `examples/**`, Agent C: `docs/**`,
`llm.md`, `ROADMAP.md`, website, VS Code extension). Implementers add nothing that
is not listed here. Anything not listed here is unchanged from v0.2.6.

Scope: the `package.json` `typeSystem` mode, the removal of the old native-type
machinery, the native-mode numeric rules, `parseTo`, `JSON.parse<T>` integer
checks, the `import native` C-type table, the package-boundary conversion table,
and the standard-library signature table.

---

## 1. Modes

### 1.1 The setting

`package.json` gains exactly two accepted values for `typeSystem`:

| Value | Meaning |
| --- | --- |
| `"typescript"` | Default when absent. Ordinary TypeScript-like cp3. |
| `"native"` | Rust-like fixed-width numeric vocabulary. |

One mode per package. No per-expression overrides, no mixing inside a package.
Each package compiles in its own mode; the mode is recorded by the package's own
`package.json`, which already ships verbatim inside every `.cp3pak` and is read
when the dependency is loaded (no pak format change).

### 1.2 Old values are hard errors

`"rust"` and `"cpp"` (and any other string) are rejected when the project is
loaded, with a CLI-level error in the style of the other manifest errors:

```
cp3c: package.json: "typeSystem": "rust" is no longer supported.
v0.3.0 has two modes: "typescript" (default) or "native".
Switch the manifest to "native" and fix the old type sites by hand
(i8/i16/i32/i64/i128/u8/.../usize/isize/f32/f64/bool).
```

### 1.3 Prefixes are removed

The `r_'…'`, `c_'…'` and `ts_'…'` type-name prefixes are removed from the
language. A prefixed type annotation is an error:

```
the r_/c_/ts_ type prefixes were removed in v0.3.0.
Use the project's mode instead: "typescript" spells number/string/boolean;
"native" spells i8..i128/u8..u128/isize/usize/f32/f64/bool.
```

Old prefixed sites are fixed by hand (migration rule §8).

### 1.4 `strictNumericCasts` is removed

A manifest containing `strictNumericCasts` (any value) is a hard error:

```
"strictNumericCasts" was removed in v0.3.0.
Native mode has no implicit numeric conversions at all, and typescript mode
has no native types — delete the field.
```

---

## 2. TypeScript mode (default)

Ordinary cp3, unchanged from v0.2.6 except where this document says otherwise:

- Types: `number` (IEEE double in generated C++), `string`, `boolean`, arrays,
  classes, interfaces, unions, generics, enums, promises — as today.
- Globals: `parseInt`, `parseFloat` (JS semantics, precision-losing — the
  supported way to deliberately lose precision), `parseTo` (checked, §3.6),
  `isNaN`, `isFinite` — as today.
- No native integer types. `i32` and friends in a typescript package are unknown
  type names with the suggestion "native integer types are only available in a
  native-mode package (\"typeSystem\": \"native\")".
- No `bigint` (dropped in v0.3.0 — see §9). `BigInt`/`Number` are not cp3 names.
- Integer literals are `number` (no native defaulting).
- Numeric conditions are banned in this mode too (§3.4, CP3809).
- `JSON.parse`/`JSON.stringify` unchanged (§3.7).
- Array indexing unchanged (number index, today's bounds behavior).

---

## 3. Native mode

### 3.1 Types and representation

The complete native scalar list:

```
i8  i16 i32 i64 i128   isize
u8  u16 u32 u64 u128   usize
f32 f64
bool
string
```

- No `number`, `bigint`, `Number()`, `parseInt`, `parseFloat` in this mode.
  `number`/`boolean` are unknown type names with suggestions (`f64`, `bool`);
  `parseInt`/`parseFloat` are unknown names pointing at `parseTo`.
- Non-numeric types (undefined, null, void, object, arrays, classes, interfaces,
  unions with at most one non-nullish native alternative, generics, enums,
  promises) are unchanged.
- Generated C++ spelling:

| cp3 type | C++ type |
| --- | --- |
| i8/i16/i32/i64 | `std::int8_t` / `std::int16_t` / `std::int32_t` / `std::int64_t` |
| u8/u16/u32/u64 | `std::uint8_t` / `std::uint16_t` / `std::uint32_t` / `std::uint64_t` |
| i128 / u128 | `__int128` / `unsigned __int128` (clang x86_64; a clear compile error on targets without it) |
| isize / usize | `std::ptrdiff_t` / `std::size_t` (both 64-bit on the supported x86_64 targets) |
| f32 / f64 | `float` / `double` |
| bool / string | `bool` / `std::string` |

### 3.2 Literals

- An integer literal defaults to `i32`. An un-annotated binding widens in this
  order until the literal fits: `i32 → i64 → u64 → i128 → u128`. A literal that
  does not fit `u128` is a compile error.
- In a binary operation the literal takes the other operand's type when it fits
  that type (so `u8Value + 1` is a `u8` operation, checked at `u8`).
- Float literals default to `f64`; `f32` only through an annotation. A float
  literal outside `f64` range is a compile error.
- The fit check reads the literal's exact source spelling (decimal, `0x`, `0b`,
  `0o`, `_` separators, optional sign), so 64/128-bit boundaries initialize
  exactly.

### 3.3 Arithmetic — no implicit conversions

- There are no implicit numeric conversions. `i32 + f64`, `i32 + i64`,
  `u8 + i8`, `usize + u64`, `f32 + f64` and every mixed-signedness operation are
  compile errors (CP3411) naming both types and suggesting `parseTo<T>(x)`.
- The same rule applies to assignments, arguments and returns: a value of one
  native numeric type never flows into a slot of another native numeric type
  without `parseTo`.
- The old integral promotions are gone: `u8 + u8` is a `u8` operation (checked
  at `u8`), not `i32`.
- Integer arithmetic traps on overflow (`+ - * / %`, unary `-`, `++`, `--`, and
  the compound assignments): a cp3 `Error` is thrown. The compiler drops the
  check where it proves the range cannot overflow (the opt_guard machinery).
  Division by zero and `INT_MIN / -1` throw. Division truncates toward zero and
  `%` takes the dividend's sign (unchanged).
- Unary `-` on an unsigned type is a compile error.†
- Shifts keep their v0.2.6 checked behavior.†
- `wrappingAdd`, `wrappingSub`, `wrappingMul` (camelCase; `wrappingMul` already
  exists, `wrappingAdd`/`wrappingSub` are new) wrap at the receiver's width and
  never trap — the hashing escape hatch.

### 3.4 Conditions are boolean — in both modes

`if`, `while`, `do-while`, `for` and the ternary test must be `bool`, in **both**
typescript and native mode. `if (3)` is a compile error; `if (3 > 0)` is fine.
New diagnostic **CP3809** (Banned JavaScript Syntax band):

```
CP3809: a condition must be a boolean; a numeric condition is banned
JavaScript syntax — write `if (x > 0)` instead of `if (x)`.
```

`!`, `&&` and `||` operands keep JS truthiness (unchanged).

### 3.5 Arrays, indexing, lengths

- An array index must be an integer type (native mode). A `number`/float index
  in native mode is a compile error. Typescript mode is unchanged.
- A negative index counts back from the end (D99) for array/string/typed-array
  bracket reads and writes. An index still out of range after that adjustment
  throws a runtime `Error` naming the index and the length:
  `index -4 out of range for length 3`.
- A literal index that is out of range on a statically known length (array or
  typed-array literal) is a compile error.
- `.length` is `usize` in native mode — for arrays, strings and typed arrays;
  collections' `.size()` is `usize` too. Typescript mode keeps `number`.

### 3.6 `parseTo`

`parseTo<T>(value)` and `parseTo(value, T)` exist in both modes and never lose
information silently:

- Typescript mode: `parseTo<number>(x)` / `parseTo(x, number)` — string→number
  and number→number, as today. `parseInt`/`parseFloat` remain the deliberate
  precision-losing parsers.
- Native mode: the target is any native numeric type — string→`i8..i128`/
  `u8..u128`/`isize`/`usize`/`f32`/`f64`, and numeric→numeric (including
  numeric→`string`, as today).
- A string-literal source is checked at compile time (unrepresentable literal =
  compile error, CP3401 family).
- A runtime string that is not valid text throws `SyntaxError`; a value out of
  the target's range, or an inexact conversion (fraction → integer), throws
  `RangeError` naming the value and the target. Never a silent truncation.
- New warning **CP3521** when the source is a non-literal `string` and the call
  is not inside a `try` block:

```
CP3521 (warning): parseTo with a non-literal string argument outside a try
block can throw SyntaxError/RangeError at runtime.
```

### 3.7 `JSON`

- Typescript mode: unchanged (number fields are doubles; no range checks).
- Native mode, `JSON.parse<T>`: every integer-typed value in `T` — a field, a
  nested field, or an array element whose type is `i8..i128`/`u8..u128`/
  `isize`/`usize` — is parsed as an exact integer:
  - a fraction in an integer slot throws `SyntaxError` naming the field;
  - a value outside the type's range throws `RangeError` naming the field and
    the range.
- `f32`/`f64` fields accept any decimal text `f64` can hold; a magnitude beyond
  `f64` range throws `RangeError`.
- `string`/`bool`/object fields are unchanged.
- `JSON.stringify`: native integers serialize as their exact decimal text;
  floats keep today's number formatting.

---

## 4. `import native` (C libraries)

- Native-mode packages only. `cp3 native-install <sdk>` inside a typescript
  package is refused with an error; `import native "id" as alias` inside a
  typescript package is a compile error ("native bindings require a native-mode
  package").
- One static C-type table (parameters and returns):

| C type | cp3 type |
| --- | --- |
| `signed char` | `i8` |
| `unsigned char` | `u8` |
| `short` | `i16` |
| `unsigned short` | `u16` |
| `int` | `i32` |
| `unsigned int` | `u32` |
| `long long` | `i64` |
| `unsigned long long` | `u64` |
| `float` | `f32` |
| `double` | `f64` |
| `bool` | `bool` |
| `size_t` | `usize` |
| `ptrdiff_t` | `isize` |
| `long` | target width: 4 bytes → `i32`, 8 bytes → `i64` |
| `unsigned long` | target width: 4 bytes → `u32`, 8 bytes → `u64` |
| plain `char` | `i8` where char is signed, `u8` where unsigned† |

- `long`/`unsigned long`/`char` follow the **target triple recorded in the
  binding's `native.json`**, not the compiler host.
- Any other C type (pointer types, `long double`, `int128_t`, `wchar_t`,
  function pointers, unbound structs, …) is recorded in the binding but is a
  compile error **only when the function or field that uses it is referenced**
  by cp3 code. A declared-but-unreferenced function with an unmapped type is not
  an error.

---

## 5. Packages and the boundary

- Each package compiles in its own mode (§1.1). Conversions at a package
  boundary depend only on the **declared** types on the two sides:

| Direction | Declared types | Conversion |
| --- | --- | --- |
| native → typescript | `i8 i16 i32 u8 u16 u32 f32 f64` | `number` (exact) |
| native → typescript | `i64 u64 isize usize i128 u128` | decimal `string` (exact; the consumer chooses `parseInt`/`parseFloat` for a lossy number, or `parseTo` for a checked one) |
| typescript → native | `number` → `f64` | exact |
| typescript → native | `string` → integer-typed parameter | parsed at the boundary; bad text → `SyntaxError`, out of range → `RangeError` |
| typescript → native | `number` → integer-typed parameter | compile error (no silent truncation) |
| anything else | — | compile error |

- The boundary conversion is emitted from the declared parameter/return types;
  there is no other coercion across a package boundary.
- Inside one package there is exactly one mode; cross-mode values only ever
  move through the table above.

---

## 6. Standard-library signature table

One table; typescript mode keeps `number` on every row (as today). Native mode
uses the native width. "Smallest fitting type for protocol ranges" is realized
by the kind rows below.

### 6.1 Kind → native width

| Kind | Native type | Used by |
| --- | --- | --- |
| Status | `u16` | HTTP/WebSocket status codes, close codes |
| Port | `u16` | listen/bind ports, URL/peer ports |
| Pid | `u32` | process ids |
| ExitCode | `i32` | exit codes, child exit status |
| Timestamp | `i64` | epoch milliseconds (`Date.now`, `getTime`, `setTime`, `diffMs`, setters) |
| FileSize | `u64` | file/byte sizes (`stat().size`, memory totals) |
| Length | `usize` | lengths (`array.length`, `string.length`, typed-array `.length`, `Buffer.length`, `readFileStream` chunk sizes, `randomBytes(n)`) |
| Index | `usize` | typed-array/collections index parameters |
| Count | `usize` | counts (`cpus()`, `os.cpus`, event counts) |
| Checksum32 | `u32` | `crc32`, `crc32c`, `fnv1a32` |
| Checksum64 | `u64` | `fnv1a64`, `xxhash64` |
| ByteValue | `u8` | single-byte values (`byteAt`, `uuidVersion`) |
| SignedIndex | `isize` | `indexOf`-style results, `-1` sentinels, buffer/typed-array offsets |
| CodeUnit | `u16`† | `charCodeAt` |
| CodePoint | `u32`† | `codePointAt` |

(† new kind rows added by this contract; the lead may veto at approval.)

### 6.2 Module rows

- `std/process`: `pid`/`ppid` → Pid (u32); `exit(code)`/`exitCode`/child
  `exitCode`/`on("exit")` → ExitCode (i32); `uptime()` → f64; `hrtime()` →
  `[i64, i64]`; `exec` result size → FileSize where numeric.
- `std/os`: `cpus()` → Count (usize); `totalMemory`/`freeMemory`/`totalmem`/
  `freemem` → FileSize (u64); `loadavg()` → `[f64, f64, f64]`.
- `std/fs`: `stat().size` → FileSize; read/write lengths and `chunkSize` →
  Length; sync/async returns unchanged otherwise.
- `std/date`: `getTime`/`setTime`/`diffMs`/the `set*` returns → Timestamp (i64);
  calendar component getters/setters (`getFullYear`…`getUTCSeconds`,
  `setFullYear`…, `addDays`/`addHours`/`addMinutes`/`addSeconds` params) → i32.†
- `std/crypto`: `randomBytes`/`getRandomValues` length → Length;
  `uuidVersion` → ByteValue (u8).
- `std/hash`: `crc32`/`crc32c`/`fnv1a32` → Checksum32; `fnv1a64`/`xxhash64` →
  Checksum64.
- `std/data`: `.length` → Length; indexed access → SignedIndex; `byteAt`-style
  reads → ByteValue; write returns → Length.
- `std/collections`: `.size()` and all length/count returns → Length/Count;
  indexed access → Index; `indexOf`-style → SignedIndex.
- `std/network`: response/request `status` → Status (u16); `port`/listen/
  address().port → Port (u16); body/byte counts → Length/FileSize; server
  option `threads` (1..64) → u8.†
- `std/string`: `.length` → Length; `indexOf`/`lastIndexOf`/`search`-style →
  SignedIndex; `charCodeAt` → CodeUnit (u16); `codePointAt` → CodePoint (u32);
  `String.fromCharCode` codes → CodeUnit.
- `std/text`: `indexOf`/`lastIndexOf` → SignedIndex; lengths → Length.
- `std/typed-arrays`: `.length` → Length; indexing → SignedIndex; `BYTES_PER_ELEMENT` → u8.†
- `std/math`: every parameter and result → f64 (including `min`/`max`/`gcd`/
  `lcm`/`clamp`/`lerp`/`hypot` and the constants).
- `std/json`: numeric behavior per §3.7; no signature-width rows.
- `std/regexp`: match indices → SignedIndex; match counts → Count.
- `std/readline`, `std/io`, `std/env`, `std/console`, `std/url`,
  `std/url-extensions`: no numeric surface (URL components are strings).
- `std/parallel` + language builtins: indices/counts → SignedIndex/Count as
  today; reduction/fill parameters follow their element type.

---

## 7. Diagnostics

New or changed:

| Code | Kind | Text (abridged) |
| --- | --- | --- |
| CP3809 | error | "a condition must be a boolean; a numeric condition is banned JavaScript syntax — write `if (x > 0)` instead of `if (x)`." Applies in both modes to if/while/do-while/for/ternary tests. |
| CP3521 | warning | "parseTo with a non-literal string argument outside a try block can throw SyntaxError/RangeError at runtime." |
| CP3411 | error | Reused for every native-mode implicit numeric conversion (i32+f64, i32+i64, mixed signedness, number→int at a boundary), naming both types and suggesting `parseTo<T>(x)`. |
| CP3401 | error | Reused for compile-time-unrepresentable `parseTo` string literals and out-of-range literal array indices. |
| — | CLI error | `typeSystem` not `typescript`/`native`; `strictNumericCasts` present; `import native` in a typescript package; `native-install` in a typescript package. Manifest-style text, no code. |
| — | CLI error | Unmapped C type referenced by cp3 code (names the type and the function/field). |
| CP3302/CP3414 | error | Unknown name/type with mode-aware suggestions (`number`→`f64`, `boolean`→`bool`, `parseInt`/`parseFloat`→`parseTo`, native names in a typescript package). |

Runtime errors keep their existing style (`Error` with a message; `SyntaxError`/
`RangeError` where this document says so).

---

## 8. Migration rules (Agent B)

- Every `"typeSystem": "rust"` in `tests/**`, `benchmarks/**`, `examples/**`
  becomes `"native"` (the spellings are identical; semantics tighten per §3).
- `"typeSystem": "cpp"` fixtures and the C++-spelling vocabulary are obsolete:
  delete those cases and list them with the reason "the C++ source vocabulary
  was removed in v0.3.0; native mode replaces it".
- All `r_'`/`c_'`/`ts_'` prefixed-type fixtures are obsolete: delete with the
  reason "type prefixes were removed in v0.3.0".
- New v0-3-0 cases (§9 list) are added under `tests/areas/executions/cases/legacy/` (run cases) and `tests/areas/errors/cases/legacy/` (diagnostics).
- `benchmarks/results.md` is never edited by any agent.

## 9. Out of scope (explicitly dropped)

- `bigint`: no type, no `123n` literal, no `BigInt()`/`Number()`, no boundary
  mapping, no JSON bigint. The reserved name `BigInt` is removed from scope.
- No pak format change; no packaging change.
- `i128`/`u128` are native-mode types only (they never cross to typescript as
  numbers — they cross as strings, §5).
- `f128` and `char` are not cp3 types.

## 10. Gates (for the final report)

- Windows + Linux (WSL) corpora from clean, 0 failures (run by the lead after
  the agents finish).
- Benchmark gate with overflow-check cost reported; N/A for any language that
  did not run.
- VS Code extension tests green.
- Final report: changes, test counts before/after, deleted tests with reasons,
  performance deltas, anything open.

---

† Items marked † are consequences/judgment calls beyond the literal spec text,
flagged for the lead's approval: unary minus on unsigned, shifts unchanged,
plain `char` mapping, the CodeUnit/CodePoint/threads/BYTES_PER_ELEMENT/calendar-i32
std rows, and the literal widening cap at `u128`.