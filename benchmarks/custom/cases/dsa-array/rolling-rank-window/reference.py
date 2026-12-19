"""Oracle: mathematical cyclic permutation of an independently copied window."""
from collections import deque
values = [97 * i % 1009 - 504 for i in range(4096)]
trace = 0
for turn in range(60000):
    start, size = 1 + 187 * turn % 3711, 3 + 67 * turn % 257
    window = deque(values[start:start + size])
    window.rotate((-1, 1)[turn & 1])
    trace += (1 + turn % 17) * window[turn % size]
    values[start:start + size] = window
print(trace)
print(sum(weight * item for weight, item in zip((i % 251 + 1 for i in range(4096)), values)))
