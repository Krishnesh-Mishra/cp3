def classify(key):
    match key:
        case "a":
            return 1
        case "aa":
            return 2
        case "aaa":
            return 3
        case "aaaa":
            return 4
        case "aaaaa":
            return 5
        case "aaaaaa":
            return 6
        case "aaaaaaa":
            return 7
        case "aaaaaaaa":
            return 8
        case "aaaaaaaaa":
            return 9
        case "aaaaaaaaaa":
            return 10
        case "aaaaaaaaaaa":
            return 11
        case "aaaaaaaaaaaa":
            return 12
        case "aaaaaaaaaaaaa":
            return 13
        case "aaaaaaaaaaaaaa":
            return 14
        case "aaaaaaaaaaaaaaa":
            return 15
        case "aaaaaaaaaaaaaaaa":
            return 16
        case _:
            return 17


def main():
    keys = ("a", "aa", "aaa", "aaaa", "aaaaa", "aaaaaa", "aaaaaaa", "aaaaaaaa", "aaaaaaaaa", "aaaaaaaaaa", "aaaaaaaaaaa", "aaaaaaaaaaaa", "aaaaaaaaaaaaa", "aaaaaaaaaaaaaa", "aaaaaaaaaaaaaaa", "aaaaaaaaaaaaaaaa", "miss")
    checksum = 0
    for i in range(2_000_000):
        checksum += classify(keys[i % len(keys)])
    print(checksum)


if __name__ == "__main__":
    main()
