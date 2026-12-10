"""actor-mailbox (python entry) -- hand-rolled per-actor queues, simulated
sequentially in one coroutine (no stdlib actor primitive is used).

Phase 1 (sequential fill): MSGS messages; each draws target from a
xorshift32 generator (seed 2654435769, shifts 13/17/5, masked to
32 bits each step) and enqueues value (msg * 31 + 7) % 10007 on that
actor if its queue length (list length minus head index) is below
CAP, else counts an overflow.
Phase 2 (drain): passes over actors in index order, up to 64 items
per actor per pass via head indices, folding drained values into
the sum, awaiting asyncio.sleep(0) between passes.

Same workload and same output as every other language entry (see
the task README).
"""

import asyncio

ACTORS = 2000
CAP = 128
MSGS = 3000000
DRAIN_PER_PASS = 64
MASK = 4294967295


async def main():
    queues = [[] for _ in range(ACTORS)]
    heads = [0] * ACTORS

    state = 2654435769
    overflow = 0
    for msg in range(MSGS):
        state ^= (state << 13) & MASK
        state ^= state >> 17
        state ^= (state << 5) & MASK
        state &= MASK
        target = state % ACTORS
        value = (msg * 31 + 7) % 10007
        if len(queues[target]) - heads[target] < CAP:
            queues[target].append(value)
        else:
            overflow = overflow + 1

    drained = 0
    value_sum = 0
    while True:
        drained_this_pass = 0
        for actor in range(ACTORS):
            taken = 0
            while taken < DRAIN_PER_PASS and heads[actor] < len(queues[actor]):
                value_sum = value_sum + queues[actor][heads[actor]]
                heads[actor] = heads[actor] + 1
                drained = drained + 1
                drained_this_pass = drained_this_pass + 1
                taken = taken + 1
        if drained_this_pass == 0:
            break
        await asyncio.sleep(0)

    print(drained)
    print(value_sum)
    print(overflow)


if __name__ == "__main__":
    asyncio.run(main())
