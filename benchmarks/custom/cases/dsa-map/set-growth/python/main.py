def main():
    limit = 200_000
    items = set()
    for key in range(limit):
        items.add(key)
    checksum = 0
    for key in range(limit):
        if key in items:
            checksum += key
    print(len(items))
    print(checksum)


if __name__ == "__main__":
    main()
