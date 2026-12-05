# CP3 Roadmap

## v0.3.0 - Two type modes

Status: **in progress**

v0.3.0 replaces the old native-type machinery with two package-level type modes
and the numeric rules that go with them. The work is split across a Phase 0
contract (`docs/design/type-modes.md`) and three parallel implementation agents:
Agent A (`src/**`), Agent B (`tests/**` + `benchmarks/**` + `examples/**`), and
Agent C (`docs/**`, `llm.md`, `ROADMAP.md`, website, VS Code extension).

Summary of the release:

- **Two modes.** `package.json` `typeSystem` accepts exactly `"typescript"`
  (default) or `"native"`. One mode per package, recorded by each package's own
  `package.json`. The old `"rust"`/`"cpp"` values, the `r_'`/`c_'`/`ts_'` type
  prefixes, and `strictNumericCasts` are removed and are hard errors.
- **Native numeric rules.** A Rust-like fixed-width vocabulary including
  `i128`/`u128` (backed by `__int128` on x86_64), `isize`/`usize`, `f32`/`f64`,
  `bool`, `string`. Integer literals default to `i32` and widen
  `i32 → i64 → u64 → i128 → u128`; float literals default to `f64`; no implicit
  numeric conversions; checked overflow with `wrappingAdd`/`wrappingSub`/
  `wrappingMul`; conditions must be boolean (CP3809).
- **`parseTo` and JSON checked conversions.** `parseTo` exists in both modes and
  never loses information silently (`SyntaxError` on bad text, `RangeError` on
  out-of-range or inexact values, `CP3521` warning outside a `try`). Native-mode
  `JSON.parse<T>` range-checks every integer-typed field.
- **`import native` C table.** One static C-type → cp3-type table for parameters
  and returns; native-mode packages only.
- **Package boundaries.** One conversion table governs values crossing between a
  `"native"` and a `"typescript"` package; 64-bit-and-wider integers cross as
  decimal strings.
- **Standard-library width table.** One kind → native-width table applied
  consistently across the module pages.

## v0.4.0 - Performance upgrades

Status: **candidate backlog**

Measure each candidate against the current implementation before adopting it.
The [optimization inventory](docs/content/internal-engineering/06-optimization-inventory.md)
records mechanisms already in use, their scope, and selected benchmark results.

**Hard rule for every item below: all v0.4 work is internal.** The user-facing
language and standard-library API never change. A v0.3 program compiles
unchanged under v0.4 and produces identical observable behavior; only the
generated code, the runtime backing, and the toolchain configuration may
differ. An optimization that would require an API change is not a v0.4 item.

Program-level goals:

- Faster compilation for large module graphs.
- Better generated-code throughput and lower allocation churn.
- Improved monomorphisation and interface-dispatch code generation.
- Further escape-analysis and stack-allocation wins.
- Lower-overhead class construction and object layout.
- Faster startup and smaller native binaries.
- More performance regression coverage in the test suite.
- Aggressive RAM-footprint reduction, measured down the ladder (10 MB -> 1 MB
  -> 100 KB -> as low as possible): per-object overhead in single-digit bytes,
  empty collections at zero heap allocations, idle process RSS in the hundreds
  of kilobytes, freed memory returned to the OS, and single-core throughput
  plus TBB-class multicore scaling as the speed target.

Status column: **Planned** means evaluation or implementation is pending.
**Partial** means the row extends a mechanism already in the inventory.

**LLVM boundary:** things Clang/LLVM already do automatically to the emitted
C++ are deliberately not listed here - guaranteed copy elision and NRVO, SROA,
constant folding, loop-invariant code motion, loop unrolling, loop
interchange, strength reduction of division-by-constant, select/cmov lowering,
cross-TU inlining under `-flto`, COMDAT folding of template instantiations,
IPSCCP constant-argument specialization and function cloning, zero-cost
Itanium exception tables, automatic loop vectorization, and hot/cold
splitting and relayout under PGO/BOLT. cp3 does not re-implement the backend.
The rows below are what LLVM cannot infer on its own (closed-world semantics,
object layout, refcounting, source-level transforms, runtime/OS/library
wiring) plus hint-emission rows that *unlock* LLVM passes (`__restrict`,
`noexcept`, alignment, `unreachable`, coldness, prefetch, `[[likely]]`).

### Memory optimisation

The RAM ladder in the program goals lives or dies on this section: every
memory-related item from the v0.4 backlog is collected here, together with the
escape-analysis amplification that multiplies all of it. All of it is
internal; the user-facing language and API never change.

Two framing decisions recorded up front:

1. **Escape analysis is the load-bearing analysis, and the classic
   per-function version is the limited one.** The first group below upgrades
   it from "does this object escape this function?" to a whole-program
   lifetime and aliasing oracle: interprocedural capture summaries over cp3's
   closed-world call graph, scalar replacement (dissolve a non-escaping object
   into registers instead of merely stack-allocating it), containment analysis
   (a non-escaping container stores its elements inline, so a whole object
   graph becomes one contiguous block), and escape analysis that sees through
   `await`. Every other row in this section fires far more often once those
   proofs exist - they are the oracle's consumers (non-atomic refcounts, move
   semantics, `__restrict` emission, bounds-check elimination). This is the
   10-20k-LOC investment with the multi-times payoff.

2. **Arenas and regions are flagged, not defaults.** Per-request arenas
   recreated at high request rates inflate RSS (many concurrent arenas alive
   at once), and one long-lived or blocked request pins its whole arena, so
   the bulk-free benefit is held hostage by the slowest request. The
   arena/region rows below are therefore kept only under hard evaluation:
   size caps, fallback to pooled allocation above the cap, and a
   benchmark-gate rule that an arena design must win on throughput *and* peak
   RSS before adoption.

#### Escape-analysis amplification

| Optimization | Description | Status |
| --- | --- | --- |
| Whole-program escape analysis | Per-function EA gives up the moment a value is passed to a callee or stored in a container - which is most real code. Build the closed-world call graph and propagate does-not-capture summaries interprocedurally, so a whole call tree (`handle()` -> `validate()` -> `parse()`) is proved local at once instead of function by function. Takes EA coverage from leaf locals to entire call trees - the prerequisite that makes every other row in this section fire on real programs. | Planned |
| Scalar replacement of non-escaping objects | When EA proves an object never escapes, do not just stack-allocate it - dissolve it into independent locals, which LLVM's SROA then promotes to registers. `let p = new Point(1, 2); return p.x + p.y;` compiles to two locals and an add: no allocation, no field loads, no refcount, no object at all. Stack allocation saves the malloc; scalar replacement saves the object. | Planned |
| Broader containment analysis | Extend existing inline arrays for eligible classes and small closed interfaces to additional local object graphs. Prove element ownership and identity before changing representation. | Partial |
| Escape analysis through `await` (async frame fusion) | EA dies at every `await` today: captured objects escape into the heap promise frame. When the coroutine frame itself is proved non-escaping, fuse the await chain so the async callee's frame inlines into the caller's, and promise captures stay visible to EA. Extends every guarantee in this section to server handler code - the hottest path in the language. Amplifies the `Async without heap` row. | Planned |
| Escape analysis as a shared oracle | The same never-escapes / never-aliases / single-owner proofs drive the rest of the roadmap for free: thread-confined values get non-atomic refcounts, single-owner values get move semantics, non-escaping objects get `__restrict`/noalias emission so LLVM vectorizes loops it refuses today, known-local arrays get bounds-check elimination, provable lifetimes get `noexcept`. One analysis, many consumers - the multiplier that makes the EA investment pay back several times over. | Planned |

#### Allocation, layout and object representation

| Optimization | Description | Status |
| --- | --- | --- |
| Allocation-free by construction | Prove an object's lifetime is bounded by a known scope, then never emit a heap allocation for it. The object becomes a stack local or a register. The hot path has no allocation by design. | Planned |
| Whole-program stack fusion | When the call graph is a tree (no recursion, no shared functions), emit one function with one stack frame instead of N frames. Per-call overhead drops to zero. | Planned |
| Compile-time memory map | Compute the exact memory layout of the entire program at compile time and emit a static memory plan. Hot path becomes allocation-free by construction. | Planned |
| Object-as-bit-pattern | Encode small objects as single integers when all fields are bounded integers. `Point{x: 1, y: 2}` becomes one `uint64_t`. Removes the struct allocation and field loads. | Planned |
| Value types by default | Borrowed from Swift, Go, C# structs. Small immutable-shaped objects become stack structs, not `Ref<T>`. No allocation, no refcount. | Planned |
| Narrower storage for proven TypeScript number arrays | Numeric arrays already store unboxed elements contiguously. Evaluate narrower representations only when the value range and observable Number behavior are preserved. | Planned |
| Struct-of-arrays layout | Store hot fields of `User[]` in separate arrays when they are scanned often. Cache-friendly, vectorizable. | Planned |
| Hidden-class elimination | Closed-world types become fixed structs, with no dynamic property lookup. No lookup cost. | Planned |
| Perfect hashing for fixed keys | Objects with known keys become structs, not hash maps. Field access is one load. | Planned |
| Dictionary of keys-as-enum | Borrowed from Zig comptime. Maps with literal-only keys become indexed arrays or structs. No hashing. | Planned |
| Field reordering and packing | Sort struct fields by size and pack `bool`s together. Smaller objects, fewer cache misses. | Planned |
| Field-cache-line packing | Reorder object fields by access frequency so hot fields share a cache line and cold fields are moved elsewhere. Hot-path object access goes from 2 cache lines to 1. | Planned |
| Typed arrays as raw buffers | Map `Uint8Array` and `Float64Array` to contiguous memory with SIMD-friendly code. Fast numeric and binary work. | Planned |
| Inline nested layout | Borrowed from Goose, Cap'n Proto. Store an array of strings or objects as one contiguous block, with small strings inline. Fewer cache misses and mallocs. | Planned |
| Variable-size union layout | Borrowed from Goose. Each tagged-union value takes the size of its own variant. Less memory, denser arrays. | Planned |
| Narrow in-region links | Borrowed from Goose, Cap'n Proto. Use 1-, 2- or 4-byte offsets between objects in the same region instead of 8-byte pointers. Smaller nodes, better cache use. | Planned |
| Multiple data stacks | Borrowed from Goose. Assign growable arrays and strings to separate bump stacks, with at most one growing value on top of each. Growth never moves memory; no capacity checks. | Planned |
| Stable element addresses | Borrowed from Goose. Arrays on bump stacks never move on growth, so cached element pointers stay valid. Removes re-lookups and reserve workarounds. | Planned |
| Region inference | Borrowed from Goose, MLKit, Cyclone. Infer each allocation's lifetime (scope, caller, request, program) and allocate it in the matching bump region. Allocation is a pointer bump; free is one store. | Planned |
| Tiered layout choice per allocation site | Borrowed from JVM tiered JIT, adapted ahead of time. Pick stack, region, in-place, copy or heap by a cost model using size and call counts. Best choice per site. | Planned |
| Per-request arena | In servers, allocate everything for a request from one arena and free it at once. No per-object free. | Planned |
| Bump allocator for startup data | Allocate program-lifetime data from a bump arena. Faster allocation, no free. | Planned |
| Slab allocators per type | Allocate same-size objects from fixed pools. Less fragmentation, faster allocation. | Planned |
| Object pooling | Reuse frequently created and destroyed objects. Skips `malloc` and `free`. | Planned |
| Size-class ref pool with OS return | `RefPoolAllocator` caches up to 2 MB per type per thread and never returns memory to the OS. Replace with size-class pools shared across types under a global byte budget, with idle decay and decommit (`madvise`/`VirtualFree`). | Planned |
| Flat containers | Use flat hash maps and small vectors instead of `std::unordered_map` and `std::vector`. Cache-friendly. | Planned |
| Huge-page backing | Opt-in 2 MB pages (THP `madvise` on Linux, `MEM_LARGE_PAGES` on Windows) for large flat arrays, typed-array buffers and arena regions; fewer TLB misses on memory-bound loops. | Planned |
| Allocation-free hot paths | Report allocations inside loops, then hoist or pool them. Predictable latency. | Planned |
| Static initialization at compile time | Build module-level constants and tables in the compiler, not at startup. Zero startup cost. | Planned |

#### Refcounting and ownership

| Optimization | Description | Status |
| --- | --- | --- |
| Ownership/move analysis | If a value has one owner, emit `std::move` and skip the refcount. Removes atomic increments, a major cost. | Planned |
| Last-use move | At a variable's final use, emit `std::move`. Removes copies and refcount traffic. | Planned |
| Finer-grained non-atomic refcounts | `LocalRef` already handles eligible compilation units. Evaluate per-type or allocation-site eligibility with worker, weak-reference, and cycle-safety coverage. | Partial |
| Broader borrow inference | Extend the existing borrowed call paths to additional interprocedurally proven non-storing callees and call shapes. Check the generated ABI across modules. | Partial |
| Refcount-in-pointer | Store the refcount in the unused high bits of the 64-bit pointer instead of a separate atomic field. `retain` becomes `++(ptr >> 48)`. Removes the object header and the separate atomic increment. | Planned |
| Slim refcount header | Replace the 16-byte `std::shared_ptr` control block (two atomic counters) with a single 8-byte count header for types the compiler proves never get a `weak` reference and never cross a thread; weak-capable types keep today's layout. Saves 8-16 bytes and one cache-line touch per object. | Planned |
| RC elision and pairing | Borrowed from Swift OSSA, Lobster. Remove retain/release pairs that cancel inside a function. Fewer refcount operations. | Planned |
| Deferred / batched release | Borrowed from Nim ORC, Go GC ideas. Collect releases and free them at a safe point, such as end of request. Smoother latency, cheaper frees. | Planned |
| Copy-on-write arrays and strings | Borrowed from Swift, PHP. Share the buffer on copy and copy only on first write. Cheap passing and assignment. | Planned |
| Unique-ownership fast path for COW | Borrowed from Swift. If the refcount is 1, mutate in place with no check. Fast mutation of owned data. | Planned |

#### Strings, collections, promises and runtime structures

| Optimization | Description | Status |
| --- | --- | --- |
| Interned string literals | Share one copy of each literal; equality can become a pointer compare. Faster compares, less memory. | Planned |
| Zero-copy string interning | Intern computed strings at compile time, not just literals. Runtime strings matching an interned string get a pointer to the interned copy. String allocation drops to near-zero for the common case. | Planned |
| Rope or builder for string concatenation | Borrowed from Go builder, JVM StringBuilder. Turn `a + b + c` chains and loop appends into one builder with one allocation. Removes quadratic copying. | Planned |
| Strings as views | Lower `slice`/`substring` to `string_view` when the source outlives the slice. Removes copies. | Planned |
| Static runtime constant strings | Runtime-produced strings (`typeof` results, error class names, formatting fragments) allocate per call. Emit them as one static allocation per process. | Planned |
| Exact-fit array trim | Capacity slack - up to 2x from geometric growth and the whole remaining span from counted-push reserve - lives for the process lifetime. Reallocate long-lived arrays to exact fit once their growth loop ends or a final size becomes known. | Planned |
| Single-allocation array object | A cp3 array is `Ref<std::vector<E>>`: control block, 24-byte vector header, then the buffer - two heap blocks before the first element. Fuse count, size, capacity and elements into one allocation so an N-element array is a single block. | Planned |
| Lazy Map/Set reserve | Every `MapData` eagerly reserves 512 entries at construction (~4-16 KB per empty map, tuned for word-frequency). Start at 8-16 slots with 4x growth while small so the hot case reaches the same bucket count on its first inserts, and let the compiler hoist a reserve when the element count is provable. | Planned |
| Map key de-duplication | `MapData` stores every key twice - in the dense hash table and in the `vector<optional<K>>` insertion order, with optional padding. Move to 4-byte slot indices or a stable-entry table so a string key is stored once; halves per-entry Map/Set memory. | Planned |
| Broader closure de-erasure | Numeric pipeline fusion already emits templated lambdas for eligible callbacks. Measure other non-escaping call sites before extending that lowering. | Partial |
| Stream a proven counted source into a fused pipeline | A generated-code experiment reduced `closure-capture` from 80.3 to 45.0 ms and peak RSS from 83.3 to 6.8 MiB. Prove that the source is single-use, unaliased, and generated by a bounded counter. Preserve eager failure order and keep materialization for other sources. | Planned |
| Closure context consolidation | A closure capturing N reassigned variables allocates N separate `Cell<T>` boxes, each its own refcounted allocation. Consolidate one closure's cells into a single context object: N allocations and N refcount streams become 1, like a JS-engine context. | Planned |
| Compact nullish handles | `MaybeRef<T>` is `std::optional<shared_ptr<T>>` (24 bytes). Collapse to a pointer-sized handle with one reserved encoding where cp3 semantics allow, shrinking every optional field, weak read and union slot by 16 bytes. | Planned |
| Async without heap | If a promise never escapes, keep the state machine on the stack; fuse sequential awaits. Cheaper async. | Planned |
| `Promise.all` without heap | Use an inline array for fixed-size `Promise.all([a, b, c])`. No allocation. | Planned |
| Promise state compaction | Every promise boxes its state in a shared allocation and keeps the unhandled-rejection flag in a *separate* `make_shared<bool>`; each `then`/`catch`/`finally` link builds a `std::function<void()>` step. Fold the flag into `PromiseState` and replace the step factories with templated continuations: two heap allocations and one type erasure disappear per chain link. | Planned |
| Runtime callback de-erasure | The async/parallel core stores callbacks as `std::function` in 32 places (event loop, promise steps, worker channels, emitter, combinators): each is a heap-allocated erased closure invoked indirectly. Move to templated functors or fixed-layout task structs with a small-buffer fast path, removing per-callback allocation and letting hot continuation calls inline. | Planned |
| Pool task de-erasure | `ThreadPool::enqueue` takes a `std::function<void()>` (a heap-allocated closure) behind one global mutex + condvar. Move to trivially copyable work items on a lock-free queue (or TBB tasks) with per-worker wakeup, removing the per-chunk allocation and the lock convoy under high task rates. | Planned |
| Flat worker message copy | Structured clone deep-copies per node through `makeRef`: O(nodes) refcounted heap allocations per `postMessage`. Clone into one arena block instead - `memcpy` POD subtrees, build refcounted objects only where the receiving side needs them - making message copy O(1) allocations. | Planned |
| Zero-copy collection reads | `Map.get` returns `std::optional<V>` by value, copying a string or object per read. Add internal reference/out-parameter read paths - the fused-update `findRef` already proves the pattern - so hot `get` loops never copy the value. | Planned |
| Lean throw box | `Thrown` type-erases every thrown value into a `shared_ptr<void>` with a lambda deleter (two heap blocks per throw) plus two function pointers (`core/error.hpp`). Since v0.2 only `Error` objects are throwable, lower the box directly to `Ref<Error>` - one allocation, no erasure - and keep the generic path only for the legacy boxed-string coercion. | Planned |
| Lazy error stack capture | `Error` carries three `std::string` fields and builds the stack string eagerly in its constructor (two virtual `toString` calls). Capture `.stack` on first read and keep `name` as a per-class static string: per-error footprint drops from ~150 B to ~40 B and every throw skips a string build. | Planned |

#### I/O, startup and binary footprint

| Optimization | Description | Status |
| --- | --- | --- |
| Zero-copy parsing | Keep HTTP and JSON fields as views into the receive buffer. No string copies. | Planned |
| Broader per-connection buffer reuse | The fetch client already reuses receive storage and the server can borrow response payloads. Profile the remaining per-request allocations on long-lived connections. | Partial |
| Lazy subsystem initialization | A console-only program pays event-loop, libuv-handle and pool setup at startup today. Initialize each subsystem (uv loop, thread pool, sodium, regex engine) on first use so a small program's RSS and startup approach a bare C++ `main`. | Planned |
| Dead code removal | Remove unused functions, branches and fields across the whole project. Smaller, faster binary. | Planned |
| Tree shaking across modules | Drop unused exports, classes and methods across the whole program. Smaller binary, better cache use. | Planned |
| Identical code folding | Merge duplicate functions with `/OPT:ICF` or `--icf=all`. Smaller binary. | Planned |
| Dead-module elimination | If a module is imported but none of its exports are used, remove the entire module's codegen including runtime TUs (libsodium, libuv, etc.). Binary size drops by the size of unused modules. | Planned |
| Section GC and unwind stripping | Compile with `-ffunction-sections -fdata-sections`, link with `--gc-sections` - wired in `toolchain.cpp` for every non-debug build (hello-world exe: 1619 KiB -> 512 KiB, together with console-via-C-stdio and lazy timer statics). Remaining: strip unwind tables where the EH design allows. | Partial |
| Compiler arena and string interning | cp3c itself: allocate AST/sema nodes from per-compile arenas and intern source strings as `string_view` into the loaded buffer; lower peak compiler RSS and allocation traffic on large module graphs. | Planned |

Rows already represented in this section are not repeated in the backlog
below: in-place construction (Clang's guaranteed elision and NRVO),
compile-time ownership inference (ownership/move analysis), borrow inference
(refcount elision on borrows), non-atomic RC by default, last-use destruction
(last-use move), string views, symbol interning, shape-based objects,
whole-program devirtualization, type-based alias hints, interval/range
analysis, loop fusion, stackless async state machines, promise fusion,
result-code error paths, slab/size-class allocators, escape-free closure
inlining, profile-guided layout, perfect hashing for known string sets,
small-collection inline storage, cache-line-aware layout, prefetch insertion,
debug-only soundness checks, the per-function optimization report and the
benchmark regression gate.

### Candidate optimization backlog

Everything below is non-memory work: codegen, dispatch, toolchain, networking
and observability. Memory rows live in the section above.

| Optimization | Description | Status |
| --- | --- | --- |
| Integer inference | TypeScript `number` is a double; if the range is provably small, emit `int32_t`. Faster math, vectorizable code. | Planned |
| Bounds-check elimination | Prove that `for (i = 0; i < arr.length; i++)` needs no check inside the loop. Removes a branch per array access. | Planned |
| Closed-world devirtualization | Since every class is visible, avoid virtual calls where only one implementation exists. Enables inlining. | Planned |
| Emit `__restrict`, `const`, `noexcept` | TypeScript objects do not alias like raw pointers, so tell C++ the stronger aliasing and purity contracts. Lets Clang vectorize more. | Planned |
| Compile-time string switch | Lower `switch` on literals to a length check plus a hash/perfect-hash jump. Removes chains of string compares. | Planned |
| Monomorphization of generics | Emit one specialized copy per concrete type, with no boxing. Native speed for generic code. | Planned |
| `for...of` to indexed loop | Lower array iterators to plain pointer loops. Vectorizable code. | Planned |
| Purity analysis | Mark functions with no side effects, enabling caching, hoisting and reordering. Enables other passes. | Planned |
| Exception-free fast path | Mark provably non-throwing functions `noexcept`; use result codes internally. Smaller, faster code. | Planned |
| Cold-path marking | Add `[[unlikely]]` and `[[gnu::cold]]` to error and throw branches. Better branch layout. | Planned |
| Tail-call and recursion to loop | Turn self-recursive tail calls into loops. No stack growth. | Planned |
| Inline-caching removal | Remove runtime type checks where types are statically known. No dynamic dispatch. | Planned |
| Async fusion | Sequential awaits on already-ready values skip the scheduler. Fewer context switches. | Planned |
| Lookup-table generation | Replace pure computation over a small domain with a precomputed table. Constant-time math. | Planned |
| Integer-overflow proofs | Prove a value cannot exceed 2^53, then use `int64` instead of `double`. Integer speed. | Planned |
| SIMD intrinsics for known patterns | Use AVX2/NEON for `indexOf`, `includes`, `sum`, `fill` and `copy` on typed data. 4x to 16x on bulk operations. | Planned |
| Fast JSON | Compile typed `JSON.parse<T>` and `JSON.stringify` into schema-specific code. Several times faster than generic JSON. | Planned |
| Compile-time regex | Compile regex literals into a state machine at build time. No regex setup at runtime. | Planned |
| Compile-time validation | Compile Zod-like schemas into direct field checks. No schema interpretation. | Planned |
| Compile-time routing | Compile HTTP routes into a trie or perfect hash. Constant-time dispatch. | Planned |
| Compile-time SQL checks and prepared statements | Parse and prepare literal SQL once, with typed result structs. Less runtime parsing. | Planned |
| Batched syscalls | Use `writev`, `sendmmsg`, `io_uring` or IOCP batching where supported. Fewer kernel transitions. | Planned |
| Pipelined DB queries | Use libpq pipeline mode for multiple queries per round trip. Much lower latency. | Planned |
| Connection and statement caching | Cache prepared statements per connection automatically. Skips repeated planning. | Planned |
| Compiler flags | Evaluate `-O3`, `-march` per target, `-fno-plt`, `-fvisibility=hidden` and `-fno-semantic-interposition`. Free speed. | Planned |
| ThinLTO trade-offs | Release builds already use LTO. Compare ThinLTO against current release builds for compile time, link memory, binary size, and runtime. | Partial |
| PGO and BOLT | Profile, then rebuild and relayout using real hot paths: instrumented PGO (`-fprofile-instr-generate`/`-fprofile-instr-use`, flags already wired in `toolchain.cpp`) and sample-based AutoFDO (`-fprofile-sample-use` from perf/ETW production profiles, no instrumented build needed), then BOLT relayout. 10% to 30% typical gain. | Planned |
| Function multiversioning and runtime ISA dispatch | Release builds compile with `-march=native` (`toolchain.cpp`): fastest on the build machine, but the binary faults on older CPUs and cannot be distributed. Emit hot kernels (string ops, codecs, hashing, bulk loops) in several ISA variants - baseline, AVX2, AVX-512, NEON/SVE - behind one CPUID/HWCAPS-checked dispatch (IFUNC resolvers on ELF, a manual resolver table on Windows COFF), so a single shipped binary runs at native speed on every machine. | Planned |
| Prefetch hints | Insert prefetch in list and tree traversals. Hides memory latency. | Planned |
| False-sharing avoidance | Align per-thread data to cache lines. Better multithreaded scaling. | Planned |
| Thread-local state | Use per-thread caches and counters, merged later. No locks on hot paths. | Planned |
| Lock-free queues for the offload pool | Use MPSC ring buffers for completions. Lower pool overhead. | Planned |
| Sanitized debug builds | Run ASan and UBSan in debug mode; strip them in release mode. Catches unsafe analysis bugs. | Planned |
| Optimization report | `cp3 build --report` lists allocations, refcounts and bounds checks left in each function. Shows where to fix next. | Planned |
| Benchmark regression gate | Fail CI when a benchmark gets slower. Keeps gains from eroding. | Planned |
| Compile-time function memoization | Prove purity, then insert a result cache for any pure function called repeatedly with overlapping arguments. `fibonacci(n)` becomes O(n) instead of O(φⁿ). 100x on exponential-recursive functions. | Planned |
| Method-table elimination | If a class is never subclassed (closed world), remove its method table entirely and emit direct calls. Removes the indirection on every method call. | Planned |
| `__builtin_assume_aligned` | Tell the compiler a pointer is aligned to a known boundary, enabling SIMD vectorization. 2-4x on SIMD loops that Clang refuses to vectorize due to alignment uncertainty. | Planned |
| `__int128` for 64-bit multiplication | Multiply two 64-bit numbers and get the full 128-bit result without a library call. Avoids a function call on every 64-bit multiply. | Planned |
| `std::to_chars` / `std::from_chars` | Integer-to-string and string-to-integer without allocation, without locale, without `sprintf`. 5-10x faster than `std::to_string` for integer formatting. | Planned |
| `_BitScanForward` / `__builtin_ctz` | Count trailing zeros in one CPU instruction. 10-100x on bit-twiddling code. | Planned |
| `__builtin_unreachable` in error paths | Mark a code path as impossible when CP3 has *proved* it unreachable, enabling more optimizations. Removes error-path code from hot paths. | Planned |
| `-ffast-math` (surgical) | Disable IEEE 754 compliance on specific functions, not globally. 2-10x on numeric kernels. | Planned |
| `__builtin_panic` | Mark a compile-time-proved panic path so the compiler can eliminate it from hot paths. Improves I-cache usage. | Planned |
| Auto-vectorization help | Borrowed from Mojo, ISPC. Emit loops in a shape clang can vectorize, with alignment and no-alias hints. 4x to 16x on numeric loops. | Planned |
| Share-nothing thread handoff | Borrowed from Goose, Erlang, Go channels. Copy flat values between the loop and pool, no shared mutable state. No locks, no data races. | Planned |
| Fast hash by key type | Borrowed from Swiss tables, Rust hashbrown. Integer keys use cheap hashes, short strings use fast hashes, small maps use linear search. Faster maps. | Planned |
| Format into a caller-owned buffer | Dragonbox already supplies shortest digits. Measure writing those digits directly into JSON and console output buffers to avoid intermediate strings. Preserve the existing numeric spelling rules. | Planned |
| Timer scheduling beyond indexed cancellation | The timer heap already indexes IDs when cancellation scans accumulate. Compare an intrusive heap or timing wheel against that baseline on sparse timers, cancellation-heavy workloads, and many live connections. | Partial |
| Lock-free loop post path | Cross-thread posts to an event loop take a mutex over a `std::deque` and wake with one `uv_async_send` per post. Move to an MPSC lock-free queue with a pending-wakeup flag that coalesces redundant sends. | Planned |
| Stdout write batching | `println` issues an `fwrite` plus an `fputc` per line. Combine into one buffered write per flush - and one `WriteFile` on Windows consoles, where the per-call cost dominates - keeping byte-identical output order. | Planned |
| DNS result caching | Cache `getaddrinfo` results per hostname with TTL awareness and resolve off-loop, so repeated `fetch`/`lookup` calls to one host do not re-enter libuv's default 4-thread pool. | Planned |
| Fetch keep-alive pool | `fetch` is one connection per request with `Connection: close` today and no redirect following. Add a per-host keep-alive connection pool with TLS session resumption (and evaluate safe pipelining), so repeat requests skip connect and handshake entirely. | Planned |
| Windows accept scaling | On Windows the multi-loop server accepts on loop 0 and hands sockets via `addChildApp`. Evaluate IOCP-native shared-socket accept or per-loop binds to remove the single-acceptor bottleneck at high connection rates. | Planned |
| Topology-aware thread placement | Detect CPU quota (cgroup, Job Object) and P/E-core topology, then size and pin event loops and pool threads to performance cores - avoiding the oversubscription thrash `hardware_concurrency` alone produces on asymmetric CPUs. | Planned |
| Async fs offload | `std/fs` reads and writes run through blocking `std::ifstream` on the calling/loop thread. Move async fs onto the libuv pool (`uv_fs`) or Linux io_uring so file work never blocks an event loop, and size that pool with core count instead of the default 4. | Planned |
| Exception-heavy arithmetic diagnostic path | A preformatted, out-of-line overflow prototype did not speed up `closure-capture`. Evaluate alternatives on workloads with frequent throws before changing the runtime, and check exact diagnostic messages. | Planned |
| SIMD hex codec | Bulk Base64 already uses simdutf. Evaluate a bulk hex path with byte-exact encoding, matching invalid-input behavior, and a small-input fallback. | Partial |
| Emitter dispatch table | `EventEmitter` keeps listeners in a node-based `std::map<std::string, ...>`: every `emit` is a tree walk with string compares. Replace with a flat hash map, or a compile-time event-id-indexed array where the event set is statically known, so per-emit dispatch is one index load. | Planned |
| Route matcher preparation | The server dispatcher walks every route per request, re-splits each pattern on `/` during the match, copies each `Route` (handler refcount included) as it walks, and allocates a fresh params `Map` per parameterized match. Pre-split patterns at registration, index routes by method, hash-dispatch literal routes before the ordered wildcard/param walk, iterate without the per-route copy (registration-during-dispatch guard instead), and keep the params map lazy - the runtime half of the compile-time-routing row. | Planned |

### Library potential audit (vendored but underused)

Every vendored library was checked against how `src/` actually uses it. The
rows below are configuration fixes, unwired code paths, and backend swaps;
all are internal, and none changes a user-visible API.

| Library | Current state (evidence) | Untapped potential | Status |
| --- | --- | --- | --- |
| oneTBB | Schedules numeric parallel kernels and parallel sorting. | Verify grain-size and topology choices against single-thread and multicore Windows and Linux workloads. | Partial |
| simdjson | Parses JSON and provides the scanner used by the typed builders. | Evaluate narrower on-demand typed parse paths against the existing builders and exact-number tests. | Partial |
| moodycamel | Vendored; zero references in `src/`. Worker-channel mailboxes (`cp3/parallel/worker_channel.hpp`) and the event loop's incoming queue are `std::deque` + `std::mutex`. | Lock-free MPSC/MPMC queues for channel mailboxes, loop post paths, parallel-pool work distribution and completions - an order of magnitude cheaper per operation at high message rates. | Planned |
| PCRE2 | Hot regex patterns already prepare JIT code, with interpreter fallback. | Profile repeated matching before expanding match-data caching or changing limits. | Partial |
| libuv | Drives loops, TCP/UDP, fs events and DNS, but fs reads/writes bypass `uv_fs` (blocking `std::ifstream` in `src/std/fs/runtime.cpp`), `UV_THREADPOOL_SIZE` is never raised from the default 4, and UDP receive never batches. | uv_fs offload for async file work, threadpool sized to cores for DNS/fs-heavy servers, batched UDP receive paths, and a loop-configuration audit (signal masking, no busy polling). | Planned |
| uWebSockets | HTTP compression uses separate gzip, deflate, and Brotli encoders. WebSocket per-message compression is disabled. | Evaluate WebSocket compression separately against throughput, backpressure, and binary size. Review TLS context reuse on measured workloads. | Partial |
| simdutf | Validates text decoding and handles bulk Base64. | Evaluate UTF-16 counting, offsets, and conversion only where they preserve the API's existing string semantics and beat scalar code on representative inputs. | Partial |
| unordered_dense | Backs Map/Set values, but every map reserves 512 entries at construction and duplicates keys into an order vector. | Heterogeneous lookup (`is_transparent`) so `string_view` probes never build a temporary `std::string`, a tuned growth policy for the lazy-reserve change, and pairing with the Map key de-duplication row. | Planned |
| fast_float | Used for number parsing in std/json, env and url. | The global `parseInt`/`parseFloat`/`Number(x)` conversions (`src/runtime/src/core/runtime.cpp`) are a hand-rolled scalar path; route them through fast_float with the ECMAScript grammar adaptations. | Planned |
| xxhash | Seeded XXH3 backs Map/Set bucket hashing. | Measure individual internal hash sites before replacing their algorithms. Keep persisted identities and public checksum outputs stable. | Partial |
| openssl | TLS for std/network. | Audit: shard `SSL_CTX`/session caches per worker loop so multicore handshakes do not contend on one cache, TLS 1.3 resumption/0-RTT defaults, and confirm the vendored build enables the AES-NI/GCM assembly paths. | Planned |
| libsodium | Supplies cryptographic primitives and the seed used lazily by bucket hashing. | Profile any remaining eager crypto initialization before expanding lazy startup. | Partial |

Remaining new-vendor candidates include zlib-ng for WebSocket compression or
a measured HTTP encoder swap, and liburing for Linux syscall batching. Compare
against the current implementations before adding either dependency.
