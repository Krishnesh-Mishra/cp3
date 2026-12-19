"""runtime-soak (python entry) -- 2,000 sessions x 160 rounds of
sequential mailbox receive + await sleep(0) mock response + LCG update,
with four persist/drop/reload cycles and a boolean RSS-growth check.

Run:   python main.py

Same workload, same constants and same output in every language entry.
State init: state[a] = (97*a + 13) % MOD, so session 0's initial constant
is 13. Each round r, sessions run in order a = 0..1999: msg reads the
predecessor's current state (session 0 reads its initial constant 13),
msg = (pred + r) % MOD; after await asyncio.sleep(0),
h = (msg*31 + a + r) % MOD; state[a] = (state[a]*1103515245 + 12345 + h)
% MOD; acc = (acc + h) % MOD. After rounds 39/79/119/159 all states are
written to a temp file (one integer per line), dropped, reloaded and
the file unlinked. Output: acc, then 1 iff RSS growth < 512 MiB.

RSS: resource.getrusage().ru_maxrss * 1024 where the stdlib resource
module exists (it does not on Windows, hence the 0 fallback there);
raw RSS is never printed or folded, only the boolean. The suite's own
peak-RSS sampler in benchlib is the primary RSS observation.
"""

import asyncio
import os
import tempfile

SESSIONS = 2000
ROUNDS = 160
MOD = 1000003
INIT0 = 13
RSS_LIMIT = 512 * 1024 * 1024
TMP_NAME = "cp3-bench-runtime-soak.txt"


def rss_bytes() -> int:
    try:
        import resource

        return int(resource.getrusage(resource.RUSAGE_SELF).ru_maxrss) * 1024
    except ImportError:
        return 0


def persist_and_reload(state):
    path = os.path.join(tempfile.gettempdir(), TMP_NAME)
    with open(path, "w", encoding="ascii") as out:
        for value in state:
            out.write(f"{value}\n")
    state = None  # drop the array before reloading it
    with open(path, "r", encoding="ascii") as source:
        loaded = [int(line) for line in source if line.strip()]
    os.remove(path)
    return loaded


async def main() -> None:
    rss_start = rss_bytes()
    state = [(97 * a + 13) % MOD for a in range(SESSIONS)]
    acc = 0

    for r in range(ROUNDS):
        for a in range(SESSIONS):
            pred = INIT0 if a == 0 else state[a - 1]
            msg = (pred + r) % MOD
            await asyncio.sleep(0)  # mock response: bare event-loop yield
            h = (msg * 31 + a + r) % MOD
            state[a] = (state[a] * 1103515245 + 12345 + h) % MOD
            acc = (acc + h) % MOD
        if (r + 1) % 40 == 0:
            state = persist_and_reload(state)

    rss_ok = 1 if rss_bytes() - rss_start < RSS_LIMIT else 0
    print(acc)
    print(rss_ok)


if __name__ == "__main__":
    asyncio.run(main())
