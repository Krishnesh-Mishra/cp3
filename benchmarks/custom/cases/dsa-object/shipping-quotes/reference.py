"""Untimed semantic oracle. Invert the quote-to-route permutation and
iterate by route rather than constructing objects or iterating by quote.
"""
def expected(n=32768, days=80):
    inverse = pow(257, -1, n)
    total = 0
    for route in range(n):
        base = 125 + route * 17 % 600
        plan = route * 11 % 41
        unit = base + (0 if route % 4 == 0 else 15 + plan * 13 % 97)
        units = sum(1 + ((route - day * 19) * inverse % n + day) % 7 for day in range(days))
        total += unit * units
    return total


if __name__ == "__main__":
    print(expected())
