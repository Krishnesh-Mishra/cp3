"""async-cancellation (python entry) -- 50,000 async tasks; every even task
is cancelled after all tasks have started, and every task runs its cleanup.

Run:   python main.py

Task n waits BASE_DELAY_MS + (n % 20) ms, then adds n to fired_sum. The
main coroutine launches all 50,000 tasks, yields once (so every task has
started and registered its wait), then cancels every even n. A task whose
wait is cancelled counts `cancelled`; every task counts `finally` on the
way out (the CancelledError is re-raised after counting, so the task still
ends cancelled). Identical constants, task structure and output in every
entry; see ../README.md.
"""

import asyncio

N = 50000
BASE_DELAY_MS = 500


async def main():
    fired_sum = 0
    cancelled = 0
    finally_count = 0

    async def run(n):
        nonlocal fired_sum, cancelled, finally_count
        try:
            await asyncio.sleep((BASE_DELAY_MS + (n % 20)) / 1000)
            fired_sum += n
        except asyncio.CancelledError:
            cancelled += 1
            raise
        finally:
            finally_count += 1

    tasks = [asyncio.create_task(run(n)) for n in range(N)]

    # Yield once so every task has run to its sleep and registered its timer.
    await asyncio.sleep(0)

    for n in range(0, N, 2):
        tasks[n].cancel()

    await asyncio.gather(*tasks, return_exceptions=True)

    print(f"fired_sum={fired_sum}")
    print(f"cancelled={cancelled}")
    print(f"finally={finally_count}")


if __name__ == "__main__":
    asyncio.run(main())
