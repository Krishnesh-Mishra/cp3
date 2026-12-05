def main():
    limit = 4_000_000
    period = 257
    values = []
    for i in range(limit):
        if i % period == 0:
            values.append(i)
    print(len(values))
    print(sum(values))


if __name__ == "__main__":
    main()
