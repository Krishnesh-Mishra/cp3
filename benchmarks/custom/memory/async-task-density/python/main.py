"""async-task-density (python entry) -- 80,000 asyncio tasks suspended on
one shared gate future, then released all at once.

Run:   python main.py

Task i builds a plain Payload (s=256 chars chr(97+((i+7*j)%26)) for
j=0..255, sumCodes=sum of the char codes of s), awaits the shared gate
future with the payload, its index and sumCodes live in the suspended
frame, then returns i + sumCodes + len(s). All tasks are created first,
one asyncio.sleep(0) tick lets every scheduled task run up to the gate
await, the gate is held unresolved for 1.5s (the hold the suite RSS
sampler catches), the gate is resolved, all tasks are joined with
asyncio.gather, and the contributions are folded as a commutative sum
mod 1000000007. Output is two lines: the joined count, then the sum.

The output is identical to the cp3, JS, Go and Java entries.
"""

import asyncio

FRAMES = 80000
MOD = 1000000007
HOLD_SECONDS = 1.5


class Payload:
    def __init__(self, i):
        self.i = i
        self.s = "".join(chr(97 + ((i + 7 * j) % 26)) for j in range(256))
        self.sumCodes = sum(ord(c) for c in self.s)


async def work(i, gate):
    payload = Payload(i)
    await gate
    return payload.i + payload.sumCodes + len(payload.s)


async def main():
    gate = asyncio.get_running_loop().create_future()
    tasks = [asyncio.create_task(work(i, gate)) for i in range(FRAMES)]
    await asyncio.sleep(0)
    await asyncio.sleep(HOLD_SECONDS)
    gate.set_result(None)
    values = await asyncio.gather(*tasks)
    total = 0
    for value in values:
        total = (total + value) % MOD
    print(len(values))
    print(total)


if __name__ == "__main__":
    asyncio.run(main())
