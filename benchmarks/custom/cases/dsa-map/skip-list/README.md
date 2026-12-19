# skip-list - deterministic skip list insert, search, delete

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
Run: `python benchmarks/custom/runner/run_benchmark.py --only skip-list`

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
