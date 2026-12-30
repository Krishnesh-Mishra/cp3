# CP3 performance work plan

The speed target is first place on the nine custom network cases and both
TechEmpower Plain routes. After the speed pass, minimize peak resident memory.
Treat these as targets until a comparable run verifies them.

## How to judge a change

- Run the affected cases through cp3dev with the same release toolchain, inputs,
  worker count, warmup, load, duration and repetitions on both sides. Check
  outputs, errors and timeouts before comparing speed. Keep local runs separate
  from published results.
- Report CP3 before and after, units, percent change, best valid rank and
  fastest valid peer. Lower elapsed time and RSS are better. Higher throughput
  is better. Show medians too when the best samples hide high variation.
- Confirm a gain with repeated trials and check nearby workloads. Keep existing
  semantics, safety checks, thread ownership and portable fallbacks. Reject
  material regressions. Document unavailable tools and inconclusive trials.
- Keep changes general. Never recognize benchmark names, routes, constants or
  expected answers in the compiler or runtime. Checkpoint independently and
  record verified techniques in the internal optimization inventory.

## Experiments

| Area | Candidates and guardrails | Cases |
| --- | --- | --- |
| HTTP and WebSocket | Measure uWebSockets response dispatch, header and body copies, backpressure and libuv buffer ownership. Compare picohttpparser and llhttp only as parser alternatives, avoiding a second HTTP parse. Preserve framing, malformed-input rejection, TLS and upgrades. | health-server, health-server-multi, large-response, static-files, websocket-echo, keepalive-connections, http-client-concurrent, latency-rss, TechEmpower plaintext |
| JSON | Separate HTTP body delivery and user parsing from the simdjson path. Check which operations use the library before attributing a gain to it. | json-post-route, TechEmpower JSON, stdlib JSON cases |
| Strings | Measure StringZilla search and AVX dispatch on long inputs and the small scalar path. Verify UTF-8 boundaries and machines without AVX. | substring-search, strings-ops, char-iteration, word-frequency |
| Loops | Inspect generated C++ and vectorization first. Evaluate Google Highway for independent counted for and while loops with proven bounds, compatible arithmetic, no alias hazards or user effects. Keep the original loop for unsupported shapes, short inputs, tails and unsupported CPUs. | typed-array-sum, sum-array, compute-single-int, embedding-cosine-search |
| Code layout | Verify function and data sections and linker garbage collection in release builds. Compare profile-guided builds with ordinary builds, using separate training and validation inputs. Check BOLT and Propeller support per binary format and toolchain. | hello-world, compute-single-int, health-server |
| Allocation and peak RAM | Compare mimalloc defaults and tuning with Google TCMalloc and jemalloc where compatible. Check thread handoff, delayed frees, object lifetimes and idle retention. Avoid process-wide changes based on a single case. | refcount-churn, cyclic-object-graph, zero-copy-buffer-slice, async-task-density, runtime-soak, then all network cases |

## Operation recognition

Use existing syntax and the resolved operand types. A source spelling alone
cannot establish that an operation is safe to replace. Select a backend only
for programs using the operation and keep unrelated dependencies out of the
build. Check generated calls and linked objects in both a consumer and a
negative control.

| Candidate | When the compiler can use it | What must stay unchanged |
| --- | --- | --- |
| fast_float | Checked conversion of a runtime string to f32 or f64, including outside JSON | Full input consumption, integer precision, narrowing, underflow and error classes |
| simdjson, simdutf and StringZilla | JSON readers, bulk Base64 and Unicode conversion, byte search on supported targets | Writer-only builds, invalid input, offsets, short inputs and scalar fallback |
| Highway and NumKong | Independent vector operations or a proven contiguous dot product in ordinary loops | Bounds, aliasing, iteration order, rounding, exceptions and scalar tails. A floating-point dot product cannot generally be reassociated. |
| x86-simd-sort | Large contiguous arrays of integers under established numeric ordering, after the existing narrow-range counting path | Stable ties for observable values, custom comparator calls, CPU dispatch and existing sort fallback |
| libdivide | Reused loop-invariant integer divisors where setup can be amortized | No divide on an empty loop, checked zero and overflow, signed truncation. Leave constants to the native compiler. |
| oneTBB | Existing parallel operations and independent work where ordering is unobservable | Worker ownership, cancellation and exception order |
| mimalloc | Allocation and release across workers, with representative object size distributions | Cross-thread frees, bounded retention and server tail latency |

Keep Dragonbox for formatting. No new user-facing math or vector APIs are
needed for these experiments.

Finish by repeating the head-to-head suite and cleaning only the scratch
workspace created for these experiments.
