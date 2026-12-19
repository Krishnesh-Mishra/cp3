# Rolling rank window

Maintain a fixed 4,096-item signed score table. Each of 60,000 deterministic
updates promotes the last score of a selected segment to its first position,
or demotes the first score to last. A 3 to 259 item rotating window models
in-place reordering of neighbouring ranking buckets; alternating direction
makes both overlap orders observable. The score ranges include positives and
negatives. Print a weighted trace of sampled post-update scores and a different
weighted checksum over the entire final table. The independent Python deque
oracle emits these two lines: `473258` and `-248792`.

CP3 measures regular `i32[]` via `copyWithin`, not a typed Buffer. JavaScript
uses ordinary Array.copyWithin, Python uses ordinary list slice assignment,
and C++, Go, Rust, and Java use their standard overlap-safe native sequence moves.
Representation and language startup differ; use same-toolchain CP3 before/after
as the optimization decision. Run as a targeted custom case
(`--only rolling-rank-window`); no network or large input files are needed.

Correctness preflight on the initial Linux VM matched the independent oracle
for C++, Java, JavaScript, and Python. Go requires the genuine Go compiler;
 Rust requires rustc, and CP3 requires the pinned freshly built compiler. These three were not checked in that
initial preflight. No timings are recorded here.
