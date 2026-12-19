class Cell:
    __slots__ = ("value",)

    def __init__(self, value: int) -> None:
        self.value = value


def read(cell: Cell) -> int:
    return cell.value


def middle(cell: Cell) -> int:
    return read(cell)


def outer(cell: Cell) -> int:
    return middle(cell)


def main() -> None:
    total = 0
    for i in range(5_000_000):
        cell = Cell(i)
        total += outer(cell)
    print(total)


if __name__ == "__main__":
    main()
