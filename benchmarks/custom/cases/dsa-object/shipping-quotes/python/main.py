class Rate:
    __slots__ = ("cents",)

    def __init__(self, cents):
        self.cents = cents


class Route:
    __slots__ = ("base", "extra")

    def __init__(self, base, extra):
        self.base = base
        self.extra = extra


def surcharge(rate):
    return 0 if rate is None else rate.cents


def main():
    rates = [Rate(15 + k * 13 % 97) for k in range(41)]
    routes = [Route(125 + i * 17 % 600, rates[i * 11 % 41] if i % 4 else None)
              for i in range(32768)]
    total = 0
    for day in range(80):
        for q in range(32768):
            r = routes[(q * 257 + day * 19) % 32768]
            total += (r.base + surcharge(r.extra)) * (1 + (q + day) % 7)
    print(total)


if __name__ == "__main__":
    main()
