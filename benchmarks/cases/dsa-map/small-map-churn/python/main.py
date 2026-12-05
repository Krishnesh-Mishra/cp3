def main() -> None:
    total = 0
    for i in range(160_000):
        mapping = {key: i * 17 + key for key in range(i % 5)}
        size = len(mapping)
        total += size + mapping.get(size - 1, 0)
    print(total)


if __name__ == "__main__":
    main()
