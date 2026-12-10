"""async-task-churn (python entry) -- 600,000 sequential iterations, each
creating one fresh asyncio task that is awaited immediately.

Run:   python main.py

Per iteration i (0..599999): payload is the 64-char string chr(97 +
((i + 7*j) % 26)) for j=0..63, and sumCodes is the sum of its char
codes. One fresh asyncio task captures (i, payload, sumCodes), awaits
asyncio.sleep(0) three times (plus one extra sleep(0) when
i % 4096 == 0), and returns i + sumCodes + len(payload). The main loop
awaits that single task at once (no retention list), folds
total = (total + contribution) % 1000000007, and drops the task.

asyncio.sleep(0) is a bare event-loop yield, not a kernel timer and not
an already-resolved promise: it is Python's idiomatic resolved-yield
equivalent of `await Promise.resolve()`, and that asymmetry is stated
here rather than hidden (the same note as async-fanout and
async-frame-capture).

The output is identical to the cp3, JS, Go and Java entries.
"""

import asyncio

ITER = 600000
MOD = 1000000007


async def work(i, payload, sumCodes):
    await asyncio.sleep(0)
    await asyncio.sleep(0)
    await asyncio.sleep(0)
    if i % 4096 == 0:
        await asyncio.sleep(0)
    return i + sumCodes + len(payload)


async def main():
    total = 0
    for i in range(ITER):
        payload = "".join(chr(97 + ((i + 7 * j) % 26)) for j in range(64))
        sumCodes = sum(ord(c) for c in payload)
        contribution = await asyncio.create_task(work(i, payload, sumCodes))
        total = (total + contribution) % MOD
    print(total)


if __name__ == "__main__":
    asyncio.run(main())
