LISTENERS = 20000
ROUNDS = 1000
MOD = 65521


class Emitter:
    def __init__(self):
        self.lists = [[], [], [], []]

    def on(self, code, fn):
        self.lists[code].append(fn)

    def emit(self, code, payload):
        for fn in self.lists[code]:
            fn(payload)


def main():
    total = 0

    def make_listener(k):
        def listener(payload):
            nonlocal total
            total = (total * 31 + (payload + k)) % MOD

        return listener

    emitter = Emitter()
    for k in range(LISTENERS):
        emitter.on(k % 4, make_listener(k))

    for r in range(ROUNDS):
        for code in range(4):
            emitter.emit(code, r)

    print(LISTENERS)
    print(total)


if __name__ == "__main__":
    main()
