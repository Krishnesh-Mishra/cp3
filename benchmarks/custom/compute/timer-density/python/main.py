"""timer-density (python entry) -- register 200,000 timers, cancel every
third one immediately, then drain until every surviving timer has fired and
print how many fired and the sum of their indices.

Run:   python main.py

Timer n (0-based) gets delay 300 + ((n * 7919) % 200) ms, i.e. 300-499 ms,
so the immediate handle.cancel() in the same loop iteration always wins the
race against firing. Identical constants, cancel rule and output line in
every language entry; see ../README.md.

Mechanism: asyncio's loop.call_later schedules a TimerHandle on the event
loop's timer heap; the callback receives n as an argument, so no loop
variable is captured by the callback at all.
"""

import asyncio

N = 200000


async def main():
    loop = asyncio.get_running_loop()
    fired = 0
    total = 0
    pending = 0
    drained = loop.create_future()

    def on_fire(n):
        nonlocal fired, total
        fired += 1
        total += n
        if fired == pending and not drained.done():
            drained.set_result(None)

    # Registration is one synchronous loop with no awaits, so no callback can
    # run until the await below and `pending` is final when the first timer
    # fires.
    for n in range(N):
        delay_seconds = (300 + ((n * 7919) % 200)) / 1000.0
        handle = loop.call_later(delay_seconds, on_fire, n)
        if n % 3 == 0:
            handle.cancel()
        else:
            pending += 1

    await drained

    print(f"fired={fired} sum={total}")


if __name__ == "__main__":
    asyncio.run(main())
