"""json-stream-incremental (python entry) -- feed a 7,804,373-byte JSON array
text to a hand-written incremental scanner in 64-byte fragments, extract each
record object when its closing brace completes, parse that single record with
stdlib json.loads, and fold its fields.

Run:   python main.py

Expected output: 647211,120000 (see the task README). The scanner state
transitions are the shared pseudocode in the README; only the single-record
field extraction uses a stdlib JSON parser.
"""

import json

RECORDS = 120_000
FRAG = 64
MOD = 1_000_003


def build_text():
    parts = [
        '{"id":%d,"score":%d,"name":"item-%d","tags":["a","bb"]}'
        % (n, (n * 29) % 100000, n)
        for n in range(RECORDS)
    ]
    return "[" + ",".join(parts) + "]"


def main():
    text = build_text()

    depth = 0
    in_str = False
    esc = False
    in_rec = False
    rec = []
    h = 0
    count = 0

    for off in range(0, len(text), FRAG):
        chunk = text[off:off + FRAG]
        for c in chunk:
            if in_rec:
                rec.append(c)
            if in_str:
                if esc:
                    esc = False
                elif c == "\\":
                    esc = True
                elif c == '"':
                    in_str = False
            else:
                if c == '"':
                    in_str = True
                    esc = False
                elif c == "{":
                    if depth == 1 and not in_rec:
                        in_rec = True
                        rec = [c]
                    depth += 1
                elif c == "[":
                    depth += 1
                elif c == "}":
                    depth -= 1
                    if in_rec and depth == 1:
                        record = json.loads("".join(rec))
                        tag_sum = 0
                        for tag in record["tags"]:
                            tag_sum += len(tag)
                        h = (h * 31 + record["id"] + record["score"]
                             + len(record["name"]) + tag_sum) % MOD
                        count += 1
                        in_rec = False
                        rec = []
                elif c == "]":
                    depth -= 1

    print(f"{h},{count}")


if __name__ == "__main__":
    main()
