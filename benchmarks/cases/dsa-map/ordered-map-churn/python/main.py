def main():
    limit, removed = 150_000, 100_000
    prefix = "map-key-" * 10
    items = {}
    for i in range(limit):
        items[f"{prefix}{i:06}"] = i
    for i in range(removed):
        del items[f"{prefix}{i:06}"]
    for i in range(removed):
        items[f"{prefix}{i:06}"] = i
    values = list(items.values())
    checksum = 0
    for value in values:
        checksum = (checksum * 31 + value) % 1_000_000_007
    print(len(values))
    print(checksum)


if __name__ == "__main__":
    main()
