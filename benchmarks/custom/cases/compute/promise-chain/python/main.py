"""promise-chain (python entry) -- a 2,000,000-link chained-future drive.

Run:   python main.py

Python's standard library has no promise with .then(), so this entry
hand-rolls a minimal Future with the same shape as the C++, Go and Rust
hand-rolled entries: then(fn) queues the continuation (fn, next future) on
this future and returns the next future without running anything. The loop
below calls then() CHAIN times, building the whole chain of pending futures
before anything runs; resolve(0) on the head then drives every queued
continuation iteratively with an explicit worklist (no recursion: each
continuation's result resolves its next future, which is appended to the
worklist). Awaiting the tail is reading its value after the drive.

Every continuation takes the previous value v, counts one side-effect
increment, and returns v + 1.

The output is identical to every other language entry (see ../README.md).
"""

from collections import deque

CHAIN = 2000000


class Future:
    """Minimal queueing future: then() queues, resolve() drives."""

    def __init__(self):
        self.value = 0
        self.done = False
        self.continuations = []

    def then(self, fn):
        nxt = Future()
        self.continuations.append((fn, nxt))
        return nxt

    def resolve(self, value):
        self.value = value
        self.done = True
        queue = deque([self])
        while queue:
            current = queue.popleft()
            continuations = current.continuations
            current.continuations = []
            for fn, nxt in continuations:
                nxt.value = fn(current.value)
                nxt.done = True
                queue.append(nxt)


def main():
    side = 0

    def step(v):
        nonlocal side
        side += 1
        return v + 1

    head = Future()
    p = head
    for _ in range(CHAIN):
        p = p.then(step)

    head.resolve(0)

    print(f"final={p.value}")
    print(f"side={side}")


if __name__ == "__main__":
    main()
