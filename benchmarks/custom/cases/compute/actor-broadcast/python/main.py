import asyncio

SUBS = 2000
BROADCASTS = 15
PAYLOAD_LEN = 1024
MOD = 1000000007


async def main():
    total = 0
    invocations = 0

    def make_subscriber(s):
        async def subscriber(payload):
            nonlocal total, invocations
            await asyncio.sleep(0)
            h = 0
            for ch in payload:
                h = (h * 31 + ord(ch)) % MOD
            total = (total * 31 + h + s) % MOD
            invocations += 1

        return subscriber

    payload = "".join(chr(32 + ((i * 37) % 95)) for i in range(PAYLOAD_LEN))
    subscribers = [make_subscriber(s) for s in range(SUBS)]

    for _b in range(BROADCASTS):
        for s in range(SUBS):
            await subscribers[s](payload)

    print(invocations)
    print(total)


if __name__ == "__main__":
    asyncio.run(main())
