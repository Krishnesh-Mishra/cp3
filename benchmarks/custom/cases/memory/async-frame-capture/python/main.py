"""async-frame-capture (python entry) -- 80,000 concurrent async tasks, each
retaining a payload object across two await points.

Run:   python main.py

Task i builds a plain Payload (a=i, b=(i*31)%1000, arr=[i..i+15],
s=32 chars chr(97+((i+7*j)%26)) for j=0..31), awaits asyncio.sleep(0)
twice with the payload live in the coroutine frame, then returns
a+b+sum(arr)+sum(ord(c) for c in s). All tasks are created first, joined
with asyncio.gather, and folded by index: total=(total*31+v)%1000003.

The output is identical to the cp3, JS, Go and Java entries.
asyncio.sleep(0) is a bare event-loop yield, not a kernel timer; that is
Python's idiomatic zero-delay await.
"""

import asyncio

FRAMES = 80000
MOD = 1000003


class Payload:
    def __init__(self, i):
        self.a = i
        self.b = (i * 31) % 1000
        self.arr = [i + k for k in range(16)]
        self.s = "".join(chr(97 + ((i + 7 * j) % 26)) for j in range(32))


async def work(i):
    payload = Payload(i)
    await asyncio.sleep(0)
    await asyncio.sleep(0)
    total = payload.a + payload.b
    total += sum(payload.arr)
    total += sum(ord(c) for c in payload.s)
    return total


async def main():
    tasks = [asyncio.create_task(work(i)) for i in range(FRAMES)]
    values = await asyncio.gather(*tasks)
    folded = 0
    for value in values:
        folded = (folded * 31 + value) % MOD
    print(folded)


if __name__ == "__main__":
    asyncio.run(main())
