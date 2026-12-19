"""worker-transfer (python entry) -- persistent multiprocessing pool echo.

Run: python main.py

4 persistent worker processes (multiprocessing.Pool created once),
800 rounds, one request per worker per round = 3200 transfers.
Transfer index t = round * 4 + worker, kind = t % 3 (see README).
On Windows workers are spawned and re-import this module, so the
worker function must be top-level and main() is behind the guard.
"""

import multiprocessing

WORKERS = 4
ROUNDS = 800
MOD = 1000003


def echo(msg):
    return msg


def make_msg(t):
    kind = t % 3
    if kind == 1:
        values = [(i * 37 + t * 101) % 10007 for i in range(1024)]
        return {"id": t, "kind": kind, "text": "", "inner": {"values": values}}
    if kind == 0:
        # Period 26: (i * 7) % 26 repeats every 26 characters.
        block = "".join(chr(97 + ((i * 7 + t * 13) % 26)) for i in range(26))
        text = (block * 2521)[:65536]
    else:
        # Period 94: (i * 31) % 94 repeats every 94 characters.
        block = "".join(chr(33 + ((i * 31 + t * 17) % 94)) for i in range(94))
        text = (block * 349)[:32768]
    return {"id": t, "kind": kind, "text": text, "inner": {"values": []}}


def fold(reply, total):
    total = (total * 31 + reply["kind"]) % MOD
    if reply["kind"] == 1:
        seq = reply["inner"]["values"]
        length = len(seq)
        first = seq[0]
        last = seq[-1]
        s = sum(seq) % MOD
    else:
        text = reply["text"]
        length = len(text)
        first = ord(text[0])
        last = ord(text[-1])
        s = sum(text.encode("ascii")) % MOD
    total = (total * 31 + length) % MOD
    total = (total * 31 + first) % MOD
    total = (total * 31 + last) % MOD
    total = (total * 31 + s) % MOD
    return total


def main():
    total = 0
    with multiprocessing.Pool(WORKERS) as pool:
        for round_index in range(ROUNDS):
            msgs = [make_msg(round_index * WORKERS + w) for w in range(WORKERS)]
            replies = pool.map(echo, msgs)
            for reply in replies:
                total = fold(reply, total)
    print(ROUNDS * WORKERS)
    print(total)


if __name__ == "__main__":
    main()
