"""megamorphic-calls (python entry) -- mono vs megamorphic call sites. The
mono phase fills a list of 200,000 Circles only and folds every area()
through the shared call site; the mega phase refills the same fold with a
mixed list of four shape classes.

Run:   python main.py

Same workload and same output in every language entry (expected output in
the task README). CPython attribute lookup and bound-method calls are the
dispatch cost.
"""

COUNT = 200_000
MOD = 65521


class Circle:
    def __init__(self, radius):
        self.radius = radius

    def area(self):
        return self.radius * self.radius


class Square:
    def __init__(self, side):
        self.side = side

    def area(self):
        return self.side * self.side


class Rect:
    def __init__(self, width, height):
        self.width = width
        self.height = height

    def area(self):
        return self.width * self.height


class Triangle:
    def __init__(self, base, height):
        self.base = base
        self.height = height

    def area(self):
        return (self.base * self.height) // 2


def main():
    array_mono = []
    for i in range(COUNT):
        array_mono.append(Circle(i % 97 + 1))

    total = 0
    for i in range(COUNT):
        shape = array_mono[i]
        total = (total * 31 + (shape.area() % MOD)) % MOD

    array_mega = []
    for i in range(COUNT):
        kind = i % 4
        if kind == 0:
            array_mega.append(Circle(i % 97 + 1))
        elif kind == 1:
            array_mega.append(Square(i % 89 + 1))
        elif kind == 2:
            array_mega.append(Rect(i % 83 + 1, i % 79 + 1))
        else:
            array_mega.append(Triangle(i % 73 + 1, i % 71 + 1))

    for i in range(COUNT):
        shape = array_mega[i]
        total = (total * 31 + (shape.area() % MOD)) % MOD

    print(COUNT)
    print(total)


if __name__ == "__main__":
    main()
