"""actor-ping-pong (python entry) -- two async actors exchanging messages.

Run:   python main.py

Two mutable future slots, one per direction (to_pong: ping -> pong,
to_ping: pong -> ping), each an asyncio future created fresh per round.
The receiver of a slot installs the fresh future for the next round
before the sender can send again: pong replaces to_pong right after
awaiting it and before replying, and ping replaces to_ping right after
awaiting a reply and before sending the next round. Strict alternation
means at most one message is in flight, so the fresh slot is always in
place when the next send happens. Same workload and same output as
every other entry.
"""

import asyncio

ROUNDS = 750000
MOD = 1000000007


async def main():
    loop = asyncio.get_running_loop()
    to_pong = loop.create_future()
    to_ping = loop.create_future()
    acc = 0
    last = 0

    async def pong():
        nonlocal to_pong
        for _ in range(ROUNDS):
            v = await to_pong
            to_pong = loop.create_future()
            to_ping.set_result(v + 1)

    async def ping():
        nonlocal to_ping, acc, last
        for r in range(ROUNDS):
            to_pong.set_result(r)
            reply = await to_ping
            to_ping = loop.create_future()
            acc = (acc + reply) % MOD
            last = reply

    pong_task = asyncio.create_task(pong())
    await ping()
    await pong_task

    print(acc)
    print(last)


if __name__ == "__main__":
    asyncio.run(main())
