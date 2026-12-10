---
title: "skip-list"
description: "Insert the keys 0..99999 ascending into a skip list, search every key, delete every even key, then search every key again. Constants: N = 100000, MAXLVL = 12, MOD = 65521."
---
Insert the keys `0..99999` ascending into a skip list, search every key,
delete every even key, then search every key again. Constants:
`N = 100000`, `MAXLVL = 12`, `MOD = 65521`.

Every entry uses the same representation: one node object per key with
fields `key` and `forward` (an array of node references whose length is
the node's level), plus a head sentinel with `key = -1` and 12 forward
slots, all initially null.

The level of a key is deterministic, counted from the high bits of a
multiplicative hash so that it does not depend on the key's parity
(counting low bits would give every odd key level 1, and deleting the
even keys would leave a plain sorted list):

```text
z = ((key + 1) * 2654435761) % 4294967296
level = 1
while z >= 2147483648 and level < 12:
    level += 1
    z = (z * 2) % 4294967296
```

`descent(key, update)` walks from the head at levels 11 down to 0,
advancing while the next node's key is smaller than the target, and
records the last node below the target at each level in `update`.
`insert` links a new node at levels below its level. `remove` splices
the found node out at levels below its level and decrements `size`.
`search` descends while the next node's key is at most the target,
counting every forward step, folds `total = (total * 31 + steps) % MOD`,
and folds one extra `1` when the key is found. Phases: insert all keys,
search all keys, remove every even key, search all keys again.

Expected stdout (2 lines): `50000` then `18096`.
Run: `python benchmarks/runner/run_benchmark.py --only skip-list`

Deviations (syntax/ownership only, no algorithmic differences): Goose
has no references, so its nodes live in a pool array whose `forward`
slots hold pool indices (`-1` is null) and it keeps one shared `update`
array instead of allocating one per operation. Rust holds nodes as
`Rc<RefCell<Node>>` references and leaks the list at exit instead of
dropping the deep level-0 chain. Cp3 writes forward slots through a
bare-`Node` helper (`setFwd`), because writes through a `Node | null`
binding do not dereference in code generation, and fills forward arrays
by pushing a typed null variable (pushing the null literal directly
would leave an engaged optional holding a null handle).

## Results

_Updated 2026-12-09T14:29:36 by `python benchmarks/runner/run_benchmark.py --only skip-list --reps 3`._

```text
  * skip-list  expected = 50000
18096 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  goose       61.10    59.96   238.2   85.6  32.24x faster     14.4       58
  cpp         64.55    64.37   192.7   69.1  30.51x faster     12.0       23
  go          68.99    65.67   756.7  134.0  28.55x faster     12.3     1754
  rust        78.42    76.12   390.4   99.5  25.12x faster     13.7      843
  java        133.6    132.4   134.1    0.7  14.75x faster     53.2        2
  js          173.4    167.5   179.8    3.5  11.36x faster     66.1        -
  python     1093.9   1091.4  1099.7    0.4   1.80x faster     31.7        -
  cp3        1969.9   1761.6  1974.3    6.4       baseline     22.2      541
    +  output verified: 8/8 match oracle '50000\n18096'

gate: BIG WARN (fix this): skip-list: cp3 1970 ms is 30.51x cpp (65 ms), tripwire 1.20x
gate: BIG WARN (fix this): skip-list: cp3 1970 ms is 25.12x rust (78 ms), tripwire 1.20x
gate: BIG WARN (fix this): skip-list: cp3 1970 ms is 28.55x go (69 ms), tripwire 1.00x
gate: BIG WARN (fix this): skip-list: cp3 1970 ms is 11.36x js (173 ms), tripwire 1.00x
gate: BIG WARN (fix this): skip-list: cp3 1970 ms is 1.80x python (1094 ms), tripwire 1.00x
gate: BIG WARN (fix this): skip-list: cp3 1970 ms is 14.75x java (134 ms), tripwire 1.00x
```
