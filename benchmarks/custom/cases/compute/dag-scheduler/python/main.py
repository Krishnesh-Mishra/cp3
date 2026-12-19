"""dag-scheduler (python entry) -- Kahn wavefront scheduling over a DAG.

Run:   python main.py

TASKS tasks indexed 0..TASKS-1. Task i depends on the deduplicated set
{i-1, i//2, (31*i+17)%i} (i=0: none). The scheduler repeatedly takes the
ready wave (unresolved-dependency count 0, not yet run), executes the wave
concurrently with asyncio.gather, then decrements each finished task's
dependents' counts. Task i computes val[i] = (i+1) + sum(val[dep]) modulo
MOD. After all waves, fold BY INDEX: total = sum(val[i]) % MOD and
xor_fold = val[0] ^ val[1] ^ ... .

Identical constants, generation, waves, formula and output (two lines:
total, then xor_fold) in every language entry; see ../README.md.
"""

import asyncio

TASKS = 250000
MOD = 1000000007


def deps_of(i):
    if i == 0:
        return []
    out = []
    for d in (i - 1, i // 2, (31 * i + 17) % i):
        if d not in out:
            out.append(d)
    return out


async def main():
    deps = [deps_of(i) for i in range(TASKS)]
    dependents = [[] for _ in range(TASKS)]
    remaining = [0] * TASKS
    for i in range(TASKS):
        remaining[i] = len(deps[i])
        for d in deps[i]:
            dependents[d].append(i)

    val = [0] * TASKS

    async def run(i):
        total = i + 1
        for d in deps[i]:
            total += val[d]
        val[i] = total % MOD

    ready = [i for i in range(TASKS) if remaining[i] == 0]
    while ready:
        wave = ready
        # One asyncio task per wave member, all created before the join:
        # this is the wave barrier (dependents are not decremented until
        # every task in the wave has finished).
        await asyncio.gather(*(run(i) for i in wave))
        nxt = []
        for u in wave:
            for w in dependents[u]:
                remaining[w] -= 1
                if remaining[w] == 0:
                    nxt.append(w)
        ready = nxt

    total = 0
    xor_fold = 0
    for i in range(TASKS):
        total = (total + val[i]) % MOD
        xor_fold ^= val[i]
    print(total)
    print(xor_fold)


if __name__ == "__main__":
    asyncio.run(main())
