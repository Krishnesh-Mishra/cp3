"""tool-dispatch (python entry) -- 1,000 named tools in a string-keyed map,
600,000 LCG-driven calls, hand-built serialization and byte fold.

Run:   python main.py

Same workload and output in every language entry (README has the
table/formulas/LCG/expected values). Map: dict; factory make_tool(i)
returns a callable Tool object (plain class, no __slots__) capturing
kind/p/q as instance fields.
"""

MOD = 1000003


class Tool:
    def __init__(self, kind, p, q):
        self.kind = kind
        self.p = p
        self.q = q

    def __call__(self, x):
        kind = self.kind
        p = self.p
        q = self.q
        if kind == 0:
            r = x + p
        elif kind == 1:
            r = x * p + q
        elif kind == 2:
            r = x + q * 31
        elif kind == 3:
            r = x * x + p
        elif kind == 4:
            r = x * 3 + q
        elif kind == 5:
            r = x - p + MOD
        elif kind == 6:
            r = x + q * q
        else:
            r = (x + p) * (q + 1)
        return r % MOD


def make_tool(i):
    return Tool(i % 8, i % 97, i % 53)


def main():
    tools = {}
    for i in range(1000):
        tools["tool_" + str(i)] = make_tool(i)

    state = 123456789

    def nxt():
        nonlocal state
        state = (state * 1664525 + 1013904223) & 0xFFFFFFFF
        return state

    success = 0
    fail = 0
    h = 0
    for _call in range(600000):
        idx = nxt() % 1000
        arg = nxt() % 100000
        valid = nxt() % 100
        if valid < 5:
            bad = 1000 + (nxt() % 500)
            name = "tool_" + str(bad)
            tools.get(name)
            fail += 1
            continue
        name = "tool_" + str(idx)
        tool = tools[name]
        r = tool(arg)
        s = '{"t":"' + name + '","r":' + str(r) + '}'
        for ch in s:
            h = (h * 31 + ord(ch)) % MOD
        success += 1

    print(success)
    print(fail)
    print(h)


if __name__ == "__main__":
    main()
