# StringZilla — vendoring evaluation & integration plan (EVALUATION ONLY)

Status: **vendored, NOT built, NOT wired**. No CP3 file outside
`vendor/third_party/stringzilla/` was created or edited for this change.
Nothing was compiled and no benchmark was run (per task rules; CPU busy).
The follow-up that builds archives + benchmarks + wires `std/string`
is a separate step — §5 is its exact recipe sketch.

---

## 1. Corrections to the task brief's premises (verified)

| Brief claim | Verified reality |
|---|---|
| Repo `gregorygubar/stringzilla` | **404** (`https://github.com/gregorygubar/stringzilla`). Real upstream: **`https://github.com/ashvardanian/StringZilla`** (author Ash Vardanian). |
| Amalgamated single header `sz.h` / `stringzilla.c` | True for old v3.x; **false at v5.3.2**. There is no amalgamated pair. Layout is `include/stringzilla/<domain>.h` + `include/stringzilla/<domain>/<isa>.h` backend headers (214 files) plus 17 per-domain C shim TUs in `c/stringzilla/`. |
| `sz_find`, `sz_find_any_of` | `sz_find` / `sz_rfind` exist (v5.3.2 `include/stringzilla/find.h`). The set-search names are `sz_find_byteset` / `sz_rfind_byteset` (+ `sz_find_byte_from` shortcuts). No `sz_find_any_of` symbol at this pin. |
| Static-lib build is the upstream shape | Upstream CMake defines a **header-only INTERFACE** target and a **SHARED** core (`stringzilla_shared`, plus a `-nostdlib` "bare" variant). There is **no static core target** at v5.3.2 (static exists only for the parallel `stringzillas` engines, which need the ForkUnion submodule — not vendored, not wanted). A CP3 static archive is a CP3 adaptation (§4), mirroring how mimalloc/simdutf deviate from their upstreams. |

## 2. Verified upstream facts (sources)

- **Latest stable**: `v5.3.2`, released 2026-10-25, commit
  `3cd0f9bcab97912dd36ca4ca4253f1f46b33ef8e`
  (<https://github.com/ashvardanian/StringZilla/releases> — "Latest" badge on
  v5.3.2; commit re-verified locally: `git clone --depth 1 --branch v5.3.2`
  → `rev-parse HEAD` = the same SHA, log date 2026-10-25).
- **Not vendored**: `main` carries `VERSION` = `6.0.0-rc.1` (pre-release).
  Latest-stable policy (same as neighboring pins) → v5.3.2.
- **License**: Apache-2.0, full text vendored as `LICENSE` (no upstream
  `NOTICE` file exists). Repo header: "Apache-2.0 license"
  (<https://github.com/ashvardanian/StringZilla>; raw LICENSE fetched and
  compared byte-for-byte with the clone).
- **C++ compatibility**: all public headers wrap declarations in
  `extern "C"` under `#ifdef __cplusplus` (e.g. `find.h`, `find/haswell.h:14`).
  The C++ surface (`stringzilla.hpp`, 261,572 bytes) is **not** used by this
  plan; CP3 would call the C ABI (`sz_find`…) from `string.hpp`.
- **Dispatch model** (the load-bearing design fact):
  - *Archive mode (wanted)*: `SZ_DYNAMIC_DISPATCH=1`. `c/stringzilla/find.c`
    holds thin wrappers over a function-pointer table (`sz_dispatch_table`,
    owned by `c/stringzilla/runtime.c`), populated once at load by CPUID /
    `getauxval(AT_HWCAP)` / sysctl probing. Tiers compiled in are stamped by
    upstream CMake *probes* (`probes/`, `cmake/sz_*_isa_probes.cmake`) as
    `-DSZ_USE_HASWELL=1` etc.; per-backend kernels then use per-function
    target attributes (`#pragma GCC target("avx2,bmi,bmi2,lzcnt")` in
    `find/haswell.h:26`, clang equivalent) over a **baseline** TU flag:
    x86_64 `-march=ivybridge` (MSVC `/arch:SSE2`), arm64 `-march=armv8-a`
    (MSVC `/arch:armv8.0`) — `cmake/sz_compiler_flags.cmake`,
    `set_baseline_architecture_flags`. Runtime tiers: serial(SWAR) →
    Westmere(SSE4.2) → Haswell(AVX2) → Skylake(AVX-512F/BW) → Icelake
    (byteset only); NEON → SVE → SVE2 on arm64 (`find.c` updater order).
  - *Header-only mode (rejected for archives)*: with `SZ_DYNAMIC_DISPATCH=0`
    (default in `types.h:60`), `find.h` inline-defines `sz_find` choosing
    **one** backend from compile-time `SZ_USE_*` macros, which `types.h`
    auto-derives from the *consumer TU's* flags (`__AVX2__`, `__AVX512F__`,
    `__ARM_NEON`, …; `types.h:354–427`). Portable per-triple archives cannot
    use this: a baseline x86-64 TU auto-selects serial-only. It would also
    recompile the backend headers in every user program (the simdjson
    single-TU tax, multiplied by ~15 backend headers). See §4 for the
    explicit-stamp recipe that makes archive mode work without CMake probes.
- **Build requirements per compiler** (upstream CMake, verified by reading
  `CMakeLists.txt` + `cmake/sz_compiler_flags.cmake` at v5.3.2; **none of
  this was compiled here**):
  - CMake ≥ 3.21, C99, C++11 (ABI tests go to C++20; core shims are C).
  - GCC/Clang: `-Wall -Wextra -Werror -Wfatal-errors … -Wno-error=array-bounds`
    plus `-fno-builtin-memcmp/-memchr/-memcpy/-memset` (upstream `bare`
    target adds `-pedantic -nostdlib`). CP3 must **not** import `-Werror`
    or the `-fno-builtin-*` set into its own flags — scope any of it to
    these 17 TUs only, and even then `-Wno-error=array-bounds` is required
    (documented GCC 12+ false positive on intentional wide reads).
  - MSVC: `/Oi-`, `/WX` with a waiver list, `/utf-8`, `/Zc:__cplusplus`;
    dispatch-table init via `.CRT$XCS` section + linker `/INCLUDE:` pragma
    (`runtime.c`). CP3's lanes are MinGW-GCC (windows-x64) and llvm-mingw
    Clang (windows-arm64) per `MANIFEST.md`; an MSVC lane is **UNVERIFIED**
    (upstream-only claim) and not in the neighbor matrix.
  - Loader init on GCC/Clang: `__attribute__((constructor))` in `runtime.c`.
    Fine for CP3's static-into-executable model; irrelevant to shared libs.
- **Global-symbol trap**: upstream's shared build defines
  `SZ_OVERRIDE_LIBC=1`, making `find.c` **override `memchr` everywhere and
  `memmem`/`memrchr` off-MSVC** (with an MSVC `/export:memchr` pragma).
  For CP3 this MUST be `SZ_OVERRIDE_LIBC=0` (and `SZ_AVOID_LIBC=0`). A
  toolchain-wide `memchr` interposer would silently change semantics for
  every vendor archive and user program. This is the single most dangerous
  flag in the upstream build.
- **Declaration trap**: under `SZ_DYNAMIC_DISPATCH||SZ_EXPORT`,
  `SZ_API_RUNTIME` expands to `__declspec(dllexport)` on Windows
  (`types.h:182–187`) — correct for building the DLL, wrong for a consumer
  linking a static archive. CP3 must not `#include <stringzilla/find.h>`
  with dispatch on in consumer code; §5.2 gives the wrapper-declaration
  route (5 prototypes, plain `extern "C"`).
- **Known issues / security history**: no CVE/advisory was found on the
  releases page (page 1 inspected: v5.0.5→v5.3.2). The changelog does
  record correctness fixes that justify pinning the latest stable:
  v5.3.2 "Return no match for forward searches past the string end";
  v5.3.1 "Handle large reverse-search limits w/out integer overflow",
  "Match empty searches in default string views"; v5.3.0 "Silence
  misaligned SWAR copies under UndefinedBehaviorSanitizer", "Search 2–4
  byte needles backward with SWAR"; v5.1.2 "Heap overflow in
  `sz_string_reserve`", "Over-read in the Haswell 4-lane Myers kernel";
  v5.0.6 "Guard the reverse long-needle search against a loop-bound
  underflow". **UNVERIFIED**: deeper history / GHSA database beyond the
  releases page was not searched. Residual risk noted in §7 (misaligned
  loads: `SZ_USE_MISALIGNED_LOADS=1` on x86 with direct `*(sz_u64_t*)`
  casts in `find/serial.h` — tolerated on x86, exactly the class UBSan
  flagged upstream; do not run CP3's UBSan lane over these TUs blindly).

## 3. What was vendored (exact bytes, clone-verified)

Clone: `git clone --depth 1 --branch v5.3.2 …`, HEAD asserted =
`3cd0f9bcab97912dd36ca4ca4253f1f46b33ef8e`, files copied byte-for-byte,
clone deleted. Upstream payload: **233 files, 9,237,568 bytes**; with
`VERSION.txt` + this file the directory totals 235 files / ~9.26 MB:

| path | files | bytes | origin |
|---|---|---|---|
| `VERSION.txt` | 1 | 96 | CP3 pin, mimalloc format (`<url> <tag> <sha>`) |
| `LICENSE` | 1 | 11,357 | upstream `LICENSE` (Apache-2.0) |
| `INTEGRATION.md` | 1 | — | this file |
| `include/stringzilla/*.h` (+`.hpp`) | 22 | see below | upstream `include/stringzilla/` verbatim |
| `include/stringzilla/<domain>/` (16 subdirs incl. `find/` 14 files, `compare/` 12) | 167 | — | upstream backend headers verbatim |
| `include/module.modulemap` | 1 | — | upstream Swift module map (unused by CP3) |
| `include/stringzillas/**` | 24 | — | upstream engine headers verbatim (**unused**; ForkUnion submodule NOT vendored — engines cannot build from this tree, by design) |
| `src/stringzilla/*.c` + `dispatch.h` | 18 | 77,972 | upstream `c/stringzilla/` = CMake `STRINGZILLA_SHIM_SOURCES` (17 TUs) + internal `dispatch.h` |

Upstream `include/` totals 214 files / 9,148,239 bytes. Key-file SHA-256
(as vendored): `find.h 0DBA9A0F…D979`, `types.h 8BAEA672…DD5`,
`find/serial.h CB4DD579…220`, `src/stringzilla/find.c B58DD7AE…B545A`,
`src/stringzilla/runtime.c 0E050717…99E`, `LICENSE C71D239D…0AB4`.

Deliberately **not** vendored: upstream `CMakeLists.txt`/`cmake/`/`probes/`
(the probe machinery assumes a native build machine — unusable for
CP3's cross lanes, §4), `cpp/`, all language bindings, `bench/`, `test/`,
CUDA/ROCm/Metal sources, `forkunion` submodule.

Search-only closure (for the §4 phase-2 prune): `find.h` needs only
`types.h` + `compare.h`/`compare/*` (for `sz_equal`) + `find/*` (every
backend header includes just `types.h`, `compare.h`, `find/serial.h` —
verified by grep). `runtime.c` is the coupling point: it includes the
all-domain `stringzilla.h` and calls all 16 `sz_dispatch_<domain>_update_`
functions, so the vendored set builds verbatim only as the full 17-TU lib.

## 4. Platform build-matrix plan (follow-up; archives NOT built here)

Mirror the simdutf/xxhash pattern: one archive per triple under
`lib/<triple>/libstringzilla.a`, headers shared from `include/`.
Target matrix = neighboring libs (`MANIFEST.md`: windows-x64, windows-arm64,
linux-x64, linux-arm64 for all seven compiled neighbors):

| triple | compiler (neighbor lane) | baseline flag | `SZ_USE_*` stamps (explicit, §4.1) | output |
|---|---|---|---|---|
| `windows-x64` | MinGW-w64 UCRT GCC (`build.ps1` lane) | `-march=ivybridge` | `WESTMERE=1 HASWELL=1 SKYLAKE=1 ICELAKE=1` (ICE only affects byteset) | `lib/windows-x64/libstringzilla.a` |
| `windows-arm64` | llvm-mingw `aarch64-w64-mingw32-clang` (`build-windows-arm64.ps1` lane) | `-march=armv8-a` | `NEON=1 SVE=0 SVE2=0` initially (add SVE/SVE2 only after a probe-build on real arm64 hardware) | `lib/windows-arm64/libstringzilla.a` |
| `linux-x64` | GCC (`build-linux.sh` lane) | `-march=ivybridge` | as windows-x64 | `lib/linux-x64/libstringzilla.a` |
| `linux-arm64` | `aarch64-linux-gnu-gcc` | `-march=armv8-a` | as windows-arm64 | `lib/linux-arm64/libstringzilla.a` |

Common: `-O3 -std=c99 -ffunction-sections -fdata-sections`,
`-DSZ_OVERRIDE_LIBC=0 -DSZ_AVOID_LIBC=0`, include root `include/`,
archive with the lane's `ar`/`ranlib` (+`rcsD` deterministic flag per the
mimalloc recipe, `MANIFEST.md` "mimalloc v3.7.2"). **No `-march=native`**
(would bake the build host into the archive and break the arm64 cross
lanes, where probe binaries cannot even execute). **No `-fPIC`** (static
into executables, xxhash precedent).

### 4.1 Why explicit `SZ_USE_*` stamps

Upstream stamps these from try-compile probes run at configure time.
CP3's cross lanes cannot run probes for the target. Without stamps,
`types.h` auto-derives from baseline flags → x86_64 gets `SZ_USE_HASWELL=0`
(no `__AVX2__` at `-march=ivybridge`) = serial SWAR only, silently losing
the entire point. With stamps, per-function target attributes
(`#pragma GCC target("avx2,…")`) compile the AVX2/AVX-512 kernels into the
baseline TU and the runtime table masks what the *running* CPU lacks —
the same portability contract simdutf's archive relies on. Stamps are
compile-only defines on the 17 library TUs; consumers never see them.
SVE/SVE2 stay **0** until follow-up verifies the GCC/Clang target-attribute
forms on the actual arm64 compilers (upstream gates SVE substring kernels
on `svcntb() > 16` anyway; NEON is the arm64 workhorse).

### 4.2 Script changes (follow-up, NOT done here)

- `vendor/third_party/build.ps1`: add a `$pins` row
  (`stringzilla`, `https://github.com/ashvardanian/StringZilla.git`,
  `v5.3.2`, `3cd0f9bc…`) + a build section compiling the vendored
  `src/stringzilla/*.c` (vendored-source pattern like xxhash in
  `build-windows-arm64.ps1:269`, not a fresh clone — the vendored tree
  *is* the pin) → `lib/windows-x64/libstringzilla.a` + `VERSION.txt` copy.
- `vendor/third_party/stringzilla/build-linux.sh`: NEW, cloned from
  `simdutf/build-linux-simdutf.sh` (arch arg, WSL `/mnt/*` tool guard,
  `gcc -O3` over the 17 TUs, cross `aarch64-linux-gnu-gcc` for arm64).
- `vendor/third_party/build-windows-arm64.ps1`: add `Build-StringZilla`
  next to `Build-Simdutf` (single-TU precedent lines 288–306, but 17 TUs
  + clang stamps), register in `$LIBRARIES`.
- `vendor/third_party/MANIFEST.md`: Pins row, Licenses row (§7), delivered-
  artifacts rows with bytes+SHA-256 per archive (measure at build time).

### 4.3 Prune phase (only after the benchmark gate in §6 passes)

Phase 1 builds all 17 TUs verbatim. If adopted, phase 2 shrinks it:
trim `runtime.c`'s `sz_dispatch_table_update_implementation_` to call
only `sz_dispatch_find_update_` (+ `compare`/`memory` if a future consumer
needs `sz_equal`/`sz_copy`), drop the other 14 `.c` files and the
unrelated domain headers (`cipher*`, `hash*`, `utf8_*`, `sort*`, …).
`dispatch.h`'s table struct stays (typedefs live in `types.h`); untouched
slots remain zeroed statics — safe **iff** nothing calls those entry
points (`string.hpp` would call only the find family). This edit makes
`src/stringzilla/runtime.c` CP3-modified: mark the change in-file and
record it in `MANIFEST.md` (Apache-2.0 §4(b) modified-files notice).
Expected saving: most of the archive (cipher/hash/utf8 backends are the
bulk of the instantiated code).

## 5. Exact CP3 wiring steps (follow-up; no code changed here)

### 5.1 Library consumption route

- New CP3-owned `vendor/third_party/stringzilla/CMakeLists.txt` option A
  (mimalloc precedent, `cp3_mimalloc` OBJECT): or option B (recommended,
  simdutf precedent): per-triple archives + a `NativePackagePlatform` row.
  Note `std/string` is the odd family: `src/std/string/native.hpp`
  (`kStringNativePackage`) is include-only today and, per its own header
  comment (D72), is "never selected by an import" — string methods need
  no import. So the simdjson-style import-marker selection does **not**
  apply. Recommended: compile the archive into the runtime link
  unconditionally (mimalloc `allocator.cpp` precedent), or add per-triple
  libs to `kStringNativePackage` and extend the always-linked set for
  `std/string`. Resolve this in the follow-up; do not invent a new
  selection mechanism for StringZilla alone.
  Consumer flags then mirror `std/text` (`src/std/text/native.hpp:47–50`):
  `-I vendor/third_party/stringzilla/include -L …/lib/<triple> -lstringzilla`.

### 5.2 Consumer declarations (avoid the dllexport trap)

Do **not** include `<stringzilla/find.h>` from `string.hpp` with
`SZ_DYNAMIC_DISPATCH=1` (Windows → `__declspec(dllexport)` declarations,
`types.h:184`). Instead, a small CP3-owned wrapper header in the
follow-up (e.g. alongside `std/string`'s native row) includes
`<stringzilla/types.h>` with defaults untouched (for `sz_cptr_t`/
`sz_size_t`/`sz_byteset_t`) and declares, in `extern "C"`:

```c
sz_cptr_t sz_find(sz_cptr_t, sz_size_t, sz_cptr_t, sz_size_t);
sz_cptr_t sz_rfind(sz_cptr_t, sz_size_t, sz_cptr_t, sz_size_t);
sz_cptr_t sz_find_byte(sz_cptr_t, sz_size_t, sz_cptr_t);
sz_cptr_t sz_rfind_byte(sz_cptr_t, sz_size_t, sz_cptr_t);
sz_cptr_t sz_find_byteset(sz_cptr_t, sz_size_t, sz_byteset_t const*);
```

Linkage is by symbol name against the static archive; the library TUs
self-define `SZ_DYNAMIC_DISPATCH=1` via `dispatch.h` and need no consumer
macro agreement. Gate the whole branch with `__has_include` fallback
(simdutf `std/text` precedent) so a build without the archive still
compiles the current algorithm.

### 5.3 `src/std/string/include/cp3/std/string.hpp` touch points

Current structure (verified read-only): `detail::ByteSearcher`
(lines 876–929) owns forward search — 1-byte `memchr` branch (896–904),
gated Boyer-Moore-Horspool `std::boyer_moore_horspool_searcher` branch
(905–920, gate = `useHorspoolSearch` lines 831–844: needle ≥ 4 **and**
haystack > 4×needle), else `string_view::find` (921). Reverse search is
*not* in `ByteSearcher`: `detail::rfindSingleByte` (852–867, memchr-block
scan) + `s.rfind(needle)` fallback in `lastIndexOfView` (987–1001).
Consumers: `includesView` (945), `indexOfView` (979), `replace` (1109),
`replaceAll` (1124), `split` (1166) — all through `ByteSearcher::find`;
codepoint conversion stays after the byte search in
`indexOfView`/`lastIndexOfView` (byte-offset compatibility verified in
the header comment lines 819–829, and by `sz_find` returning a raw
byte pointer — semantics-compatible by construction).

Proposed follow-up branches (inside `ByteSearcher::find`, before the
Horspool branch; empty-needle and bounds branches at 890–894 unchanged):

1. **1-byte**: keep `std::memchr` forward (CRT memchr is already SIMD;
   `sz_find_byte` is parity — upstream's own table shows glibc `strstr`
   ≈ `sz_find_best` on x86). Optionally use `sz_rfind_byte` to delete
   `rfindSingleByte` wholesale.
2. **Multi-byte, long suffix**: `needle.size() >= 2 && suffix.size() >= GATE`
   → `sz_find(suffix.data(), suffix.size(), needle.data(), needle.size())`;
   `NULL` → `npos`, else `from + (hit − suffix.data())`. Initial GATE
   suggestion: 256 bytes (tune from follow-up benchmarks; below it the
   Horspool setup / `string_view::find` is already optimal and avoids a
   dispatch-table deref + call). The Horspool searcher object can be
   dropped from `ByteSearcher` only if benchmarks cover needle ≥ 4
   shapes; keeping both costs nothing at runtime.
3. **`lastIndexOfView`**: replace both branches with `sz_rfind_byte`
   (1-byte) / `sz_rfind` (multi-byte). This is the largest expected win —
   libstdc++ `rfind` is a naive reverse search and the block-scan is
   memchr-speed only for presence, byte-speed inside the hit block.
   Keep the empty-needle path on `s.rfind` until empty-`sz_rfind`
   semantics are test-verified (upstream fixed empty-search edges in
   v5.3.1; CP3's current empty behavior is the reference).
4. **`split`/`replaceAll`**: no structural change — their
   `searcher.find(hay, at)` loops (1131–1137, 1177–1185) inherit the new
   branch per piece. Note per-call overhead is one table deref; for
   dense delimiters (`split(s, " ")` on short pieces) most calls stay
   under GATE and keep `memchr`. `sz_find_byteset` is **not** needed by
   any current CP3 code path (no char-set search in `string.hpp`);
   mention only as a future `trim`/`indexOfAny` opportunity.
5. **Not proposed**: `sz_equal`/case mapping — CP3 already has branchless
   word-at-a-time `mapAsciiCase` (header comment lines 1087–1089) and
   `compare`-based `startsWith`/`endsWith`; upstream itself notes
   equality rarely vectorizes usefully.

## 6. Honest assessment — expected wins for CP3's needle shapes

CP3's hot search shapes are short needles (`"\r\n"`, `"\r\n\r\n"`, `" "`)
over haystacks from tiny strings to whole files, plus `lastIndexOf`.
Upstream's own README perf table (Sapphire Rapids Xeon4, GCC+glibc):
~5-byte random-word find — LibC `strstr` **19.8 GB/s** vs StringZilla.C
`sz_find_best` **19.6 GB/s** (parity on x86/glibc); STL `std::string::find`
8.5 GB/s. The eye-catching numbers (34.6 vs 3.3 GB/s) are on Apple Silicon
where libc `strstr` is weak — not CP3's lanes. Per operation (estimates,
**to be replaced by follow-up benchmarks on CP3 hardware**):

| operation | current cost driver | expected StringZilla delta |
|---|---|---|
| `indexOf`/`includes`, 1-byte (`" "`) | CRT `memchr` (already AVX2) | **≈ 0** |
| `indexOf`, 2-byte `"\r\n"`, long haystack | `string_view::find` first-char loop | small–moderate (fused 2-offset SIMD compare, no per-hit `compare` call) |
| `indexOf`, ≥4-byte, long haystack | Horspool (gated) | small (already skipping; SZ adds SIMD scan + zero setup) |
| `indexOf`, absent needle, huge haystack | full scan either way | small (every cacheline is fetched regardless below 64-byte needles, per upstream docs) |
| `lastIndexOf` (any needle) | naive `rfind` / memchr-block scan | **moderate–large** (true reverse SIMD/SWAR; upstream added 2–4-byte reverse SWAR in v5.3.0) |
| `split(s, " ")` | repeated `memchr` + per-piece `substr`/alloc | ≈ 0 search-side; allocation dominates |
| `split`/`replaceAll`, multi-byte sep, large buffer | repeated `string_view::find` | small–moderate search-side; copy/alloc still dominates end-to-end |

**Verdict: the expected win is small for CP3's dominant shapes.** The
median string operation in CP3 programs is a short-needle search in a
short string, or a search whose cost is already dominated by substring
allocation/copying — exactly where StringZilla buys nothing. The real
candidates are `lastIndexOf` on large buffers and multi-byte-needle
searches over multi-KB haystacks (bulk text/IO paths). **Recommendation:
benchmark-first, adopt-only-if-measured.** Gate the follow-up on
CP3-realistic shapes (2-byte needle in 64 KB–10 MB haystacks, absent
needle, `lastIndexOf` on ≥1 MB, `split` of a large buffer); if the win
is < ~20% on those, drop the vendored tree (it costs nothing to keep
unbuilt, but don't wire it).

## 7. Risks

- **Binary size**: phase-1 (17 TUs, all domains × all ISA backends) will
  produce a multi-MB archive; archive members are only pulled if
  referenced, but `runtime.c` references every domain updater, so a
  `string.hpp`-only consumer pulls everything. The §4.3 prune is
  mandatory if adopted. Measure `size(libstringzilla.a)` and a linked
  smoke binary before/after at build time.
- **Compile time**: 17 TUs × (`types.h` 87 KB + per-domain backend
  headers), each TU compiling up to 5 ISA variants via target attributes.
  Acceptable as a once-per-triple archive build (simdutf pattern);
  unacceptable if ever switched to per-program header-only compilation.
- **Licensing attribution**: Apache-2.0. `LICENSE` is vendored;
  follow-up adds rows to `vendor/third_party/MANIFEST.md` (Pins +
  "Licenses copied" table, alongside uWebSockets' Apache-2.0 row) and a
  Ledger entry. `vendor/third_party/toolchain-notices/` is **toolchain
  provenance only** (GCC/LLVM/MinGW texts + `Sources.md`) — StringZilla
  does not belong there; if the lead disagrees, follow the `Sources.md`
  bullet pattern, but the MANIFEST row is the normative home (every other
  compiled neighbor is attributed there). Any §4.3 modification to
  `runtime.c` needs an in-file change notice (Apache-2.0 §4(b)).
- **Initialization**: GCC/Clang constructor attribute runs before `main`;
  with `-ffunction-sections` + archive semantics, verify the constructor
  object is actually pulled into executables that reference `sz_find`
  (it lives in `runtime.o`, pulled via `sz_dispatch_table` references from
  `find.o` — sound, but the follow-up smoke must prove dispatch is
  initialized, e.g. a find on a >32-byte needle returns the right offset,
  not a null fn-pointer crash).
- **UB surface**: wide/misaligned loads in serial SWAR kernels (§2);
  `-Wno-error=array-bounds` territory. Keep these TUs out of CP3's
  `-Werror`/UBSan lanes until audited. No CVE found (§2), but the
  project's rapid changelog (16 domains, weekly patches, 6.0 rc on main)
  means the pin needs re-review at every upgrade.
- **Maintenance**: upstream moves fast and restructures between majors
  (v3 amalgamation → v5 modular). Treat v5.3.2 as a frozen snapshot;
  upgrades are re-vendoring events, not `git pull`s.

## 8. Sources

- Repo / releases / latest-stable pin:
  <https://github.com/ashvardanian/StringZilla/releases>
  (v5.3.2 @ `3cd0f9bcab97912dd36ca4ca4253f1f46b33ef8e`; raw tag files via
  `raw.githubusercontent.com/ashvardanian/StringZilla/v5.3.2/…`).
- Brief's repo `gregorygubar/stringzilla`: HTTP 404 (verified).
- Build system: `CMakeLists.txt` + `cmake/sz_compiler_flags.cmake` +
  `c/README.md` at v5.3.2 (raw, fetched; then clone-verified locally).
- API: `include/stringzilla/find.h`, `types.h`, `find/{serial,haswell}.h`,
  `c/stringzilla/{find,runtime,dispatch.h}` at v5.3.2.
- Perf claims quoted: upstream README performance table (Xeon4 / M5 Pro),
  §6 caveats apply; **no CP3 benchmark was run for this evaluation**.
- Neighbor patterns: `vendor/third_party/build.ps1`,
  `build-linux.sh`, `build-windows-arm64.ps1`, `MANIFEST.md`,
  `simdutf/build-linux-simdutf.sh`, `xxhash/build-linux.sh`,
  `mimalloc/{VERSION.txt,CMakeLists.txt}`, `src/std/text/native.hpp`,
  `src/std/string/native.hpp`, CP3 `string.hpp` search layer (lines
  cited in §5.3).
