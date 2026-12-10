"""recursive-task-spawn (python entry) -- recursive async task tree.

Run:   python main.py

Tree (identical in every entry): FANOUT=3, DEPTH=10 (levels 0..10,
88573 nodes). Root is node(0, 0); the children of node(depth, index)
are node(depth+1, index*FANOUT + k + 1) for k = 0, 1, 2.

node(depth, index):
    await asyncio.sleep(0)          # yield checkpoint, before anything else
    if cancelled: return 0          # cooperative token, checked at the yield
    own = (index * 31 + depth) % MOD
    if depth == DEPTH: return own
    spawn FANOUT child tasks concurrently, await all of them
    return (own + sum(children)) % MOD

Phase A runs with the token clear. Phase B sets the token before the
root task starts, so the root alone visits the checkpoint, returns 0
and spawns nothing. Output is identical in every entry; see
../README.md. asyncio.sleep(0) is a bare event-loop yield, not a kernel
timer; that asymmetry against the JS/cp3 timer entries is the idiomatic
zero-delay primitive in each runtime and is stated in the README.
"""

import asyncio

FANOUT = 3
DEPTH = 10
MOD = 1000000007

cancelled = False


async def node(depth, index):
    await asyncio.sleep(0)
    if cancelled:
        return 0
    own = (index * 31 + depth) % MOD
    if depth >= DEPTH:
        return own
    tasks = [
        asyncio.create_task(node(depth + 1, index * FANOUT + k + 1))
        for k in range(FANOUT)
    ]
    values = await asyncio.gather(*tasks)
    return (own + sum(values)) % MOD


async def main():
    global cancelled
    phase_a = await node(0, 0)
    cancelled = True
    phase_b = await node(0, 0)
    print(f"phaseA={phase_a}")
    print(f"phaseB={phase_b}")


if __name__ == "__main__":
    asyncio.run(main())
