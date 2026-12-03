def make_triple(value):
    return [value, value + 1, value + 2]


def main():
    total = 0
    for i in range(3_000_000):
        values = make_triple(i)
        total += values[0] + values[1] + values[2]
    print(total)


if __name__ == "__main__":
    main()
