# Shipping quotes: optional surcharges shared by routes

A carrier estimates delivery charges from a rate card. Each of 32,768 routes has a base price and either no surcharge or a reference to one of 41 shared surcharge plans. For each quote, a helper reads the plan’s fee (zero if absent), adds it to the route price, and multiplies by the number of shipments. The output is the sum in cents. This workload measures building the rate card and looking up quotes together; it does not measure network or storage latency.

## Fixed workload and oracle

- Plan `k` costs `15 + (13*k mod 97)` cents. Route `i` costs `125 + (17*i mod 600)` cents. Every fourth route has no plan; other routes use plan `(11*i mod 41)`.
- Each of 80 days requests 32,768 quotes. Quote `q` visits route `(257*q + 19*day) mod 32768` and requests `1 + ((q + day) mod 7)` shipments. The multiplier 257 is coprime to the route count, so each day visits every route in a different order.
- All amounts fit exact integer arithmetic in every entry. Expected output: **4919964972**. The independent `reference.py` traverses by route, inverting the visit permutation. It is not used during timed runs.
- C++, Rust, Go, Java, JavaScript, Python and CP3 use the same optional reference and shared-plan semantics. Goose uses a pool index (−1 for no plan), the representation used in other Goose entries. It is value-equivalent, not a measurement of reference-counting overhead. Startup/runtime and representation costs differ across languages; do not treat a cross-language difference as evidence of a compiler optimization.

Run `python benchmarks/custom/runner/run_benchmark.py --only shipping-quotes` from the repository root. Compare unchanged source on baseline and candidate CP3 builds on one host, checking output before considering speed or memory.
