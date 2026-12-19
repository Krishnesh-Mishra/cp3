# linked-list - build, traverse, reverse

Build a singly linked list of 500,000 nodes in order, with node value
`((i * 31 + 7) % 10007) + 1` for position `i` (0-based). Then repeat
4 passes: traverse the whole list folding `hash = (hash * 31 + value) % 65521`,
reverse the list in place (re wiring `next` pointers), traverse and fold
again. Each fold is folded into the running total the same way, so the
total only matches if both traversal orders are correct.

Every entry uses the same plain structure: one heap node per element
linked by `next`, appended at the tail in `build()`, walked in `fold()`,
and rewired in `reverse()`. Rust and cp3 dismantle their chains link by
link before exiting, because destroying a deep chain in one drop
recurses. No arrays
or pools back the list in cp3,
C++, Rust, Go, Java, JavaScript or Python. Goose has no pointer or
reference type, so its nodes live in a pool array linked by index
(`next` holds the next pool index, `-1` ends the list); the build,
traverse and reverse operations are otherwise the same.

Expected stdout (2 lines): `500000` then `922`.
Run: `python benchmarks/custom/runner/run_benchmark.py --only linked-list`
