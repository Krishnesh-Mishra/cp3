"""bounded-async-queue (python entry) -- a hand-written bounded queue
with backpressure over asyncio futures. Four producers each put
PER_PRODUCER items (value p * PER_PRODUCER + i, so 0..999,999 exactly
once) into a circular buffer of CAP slots; a producer whose put finds
the buffer full suspends on a waiter future until a consumer frees a
slot. Two consumers take items until the queue is closed and drained,
folding a local count and sum each. The last producer to finish closes
the queue; the last consumer to finish resolves the done future the
main coroutine awaits. No sleeps: queue throughput is the measure.

Same workload and same output as every other language entry (see the
task README).
"""

import asyncio

CAP = 64
PRODUCERS = 4
PER_PRODUCER = 250000
CONSUMERS = 2


class BoundedQueue:
    def __init__(self):
        self.buf = [0] * CAP
        self.head = 0
        self.count = 0
        self.closed = False
        self.put_waiters = []
        self.get_waiters = []

    def wake_one(self, waiters):
        wake = waiters.pop(0)
        wake.set_result(0)

    async def wait_one(self, waiters):
        wake = asyncio.get_running_loop().create_future()
        waiters.append(wake)
        await wake

    async def put(self, v):
        while self.count == CAP:
            await self.wait_one(self.put_waiters)
        tail = (self.head + self.count) % CAP
        self.buf[tail] = v
        self.count = self.count + 1
        if len(self.get_waiters) > 0:
            self.wake_one(self.get_waiters)

    async def take(self):
        while self.count == 0:
            if self.closed:
                return -1
            await self.wait_one(self.get_waiters)
        v = self.buf[self.head]
        self.head = (self.head + 1) % CAP
        self.count = self.count - 1
        if len(self.put_waiters) > 0:
            self.wake_one(self.put_waiters)
        return v

    def close(self):
        self.closed = True
        while len(self.get_waiters) > 0:
            self.wake_one(self.get_waiters)


async def main():
    queue = BoundedQueue()
    done = asyncio.get_running_loop().create_future()

    producers_done = 0
    consumers_done = 0
    counts = [0] * CONSUMERS
    sums = [0] * CONSUMERS

    async def produce(p):
        nonlocal producers_done
        for i in range(PER_PRODUCER):
            await queue.put(p * PER_PRODUCER + i)
        producers_done = producers_done + 1
        if producers_done == PRODUCERS:
            queue.close()

    async def consume(c):
        nonlocal consumers_done
        count = 0
        total = 0
        while True:
            v = await queue.take()
            if v < 0:
                break
            count = count + 1
            total = total + v
        counts[c] = count
        sums[c] = total
        consumers_done = consumers_done + 1
        if consumers_done == CONSUMERS:
            done.set_result(0)

    for c in range(CONSUMERS):
        asyncio.create_task(consume(c))

    for p in range(PRODUCERS):
        asyncio.create_task(produce(p))

    await done

    total_count = 0
    total_sum = 0
    for k in range(CONSUMERS):
        total_count = total_count + counts[k]
        total_sum = total_sum + sums[k]

    print(total_count)
    print(total_sum)


if __name__ == "__main__":
    asyncio.run(main())
