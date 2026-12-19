"""state-hibernate-resume (python entry) -- 40,000 state records hibernate
to an NDJSON tmpfile and resume, 3 cycles.

Run:   python main.py

Same workload, same constants and same output as every other entry. Records
are plain dicts {"id": i, "state": s, "hist": [24 ints], "pending": [6 ints]}.
Each cycle serializes every record as one compact JSON line, writes the whole
file to the fixed working-directory file state-hibernate.tmp, drops the
in-memory list, reads the file back, parses each line with json.loads, and
advances state = (state * 31 + sum(hist) + len(pending)) % 1000000007.
The file is unlinked after each cycle. Prints one integer: the sum of all
states modulo 1000000007 after 3 cycles.
"""

import json
import os

RECORDS = 40000
HIST_N = 24
PEND_N = 6
CYCLES = 3
MOD = 1000000007
FILE = "state-hibernate.tmp"


def generate():
    records = []
    for i in range(RECORDS):
        hist = [((i + 1) * (j + 3) + 17 * j + 5) % 100 for j in range(HIST_N)]
        pending = [
            ((i + 1) * (k + 7) + 29 * k + 3) % 50 for k in range(PEND_N)
        ]
        records.append(
            {
                "id": i,
                "state": (i * 31 + 7) % MOD,
                "hist": hist,
                "pending": pending,
            }
        )
    return records


def main():
    records = generate()
    for _ in range(CYCLES):
        text = "".join(
            json.dumps(rec, separators=(",", ":")) + "\n" for rec in records
        )
        with open(FILE, "w", encoding="utf-8", newline="\n") as out:
            out.write(text)
        records = []
        with open(FILE, "r", encoding="utf-8") as source:
            lines = source.read().split("\n")
        for line in lines:
            if not line:
                continue
            rec = json.loads(line)
            rec["state"] = (
                rec["state"] * 31 + sum(rec["hist"]) + len(rec["pending"])
            ) % MOD
            records.append(rec)
        os.remove(FILE)

    total = 0
    for rec in records:
        total = (total + rec["state"]) % MOD
    print(total)


if __name__ == "__main__":
    main()
