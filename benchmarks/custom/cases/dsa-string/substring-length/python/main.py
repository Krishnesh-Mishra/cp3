def main():
    text = "abcde01234" * 1024
    checksum = 0
    for i in range(1_000_000):
        start = i % 127
        end = 2048 + i % 251
        checksum += len(text[start:end])
        checksum += len(text[start:end])
    print(checksum)


if __name__ == "__main__":
    main()
