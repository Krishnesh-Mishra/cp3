def main():
    text = "abcde01234" * 1024
    checksum = 0
    for i in range(500_000):
        start = i % 127
        end = 2048 + i % 251
        part = text[start:end]
        checksum += part.find("01234")
        checksum += part.rfind("abcde")
    print(checksum)


if __name__ == "__main__":
    main()
