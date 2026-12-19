from concurrent.futures import ProcessPoolExecutor
from heapq import merge
import sys


def make_values():
    words = "India is a Great Country".split()
    a, b = 0, 1
    sentences = []
    for _ in range(12_000):
        for j in range(len(words) - 1, 0, -1):
            a, b = b, (a + b) % 60
            k = a % (j + 1)
            words[j], words[k] = words[k], words[j]
        sentences.append(" ".join(words))
    text = " ".join(sentences).lower()
    return [ord(character) - 96 for character in text if character != " "]


def main():
    values = make_values()
    if sys.argv[1:] == ["parallel"]:
        middle = len(values) // 2
        with ProcessPoolExecutor(max_workers=2) as pool:
            left, right = pool.map(sorted, [values[:middle], values[middle:]])
        ordered = merge(left, right)
    else:
        values.sort()
        ordered = values
    checksum = 0
    for value in ordered:
        checksum = (checksum * 31 + value) % 65_521
    print(len(values))
    print(checksum)


if __name__ == "__main__":
    main()
