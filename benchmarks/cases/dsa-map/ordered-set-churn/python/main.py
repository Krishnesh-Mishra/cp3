def main():
    limit, removed = 10_000, 6_000
    prefix = "set-key-" * 10
    items = {}
    for i in range(limit):
        items[f"{prefix}{i:06}"] = None
    for i in range(removed):
        del items[f"{prefix}{i:06}"]
    for i in range(removed):
        items[f"{prefix}{i:06}"] = None
    values = list(items)
    checksum = 0
    for key in values:
        checksum = (checksum * 31 + int(key[80:])) % 1_000_000_007
    print(len(values))
    print(checksum)


if __name__ == "__main__":
    main()
