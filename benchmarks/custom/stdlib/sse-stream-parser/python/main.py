"""sse-stream-parser (python entry) -- build 300,000 SSE events in memory,
feed them to a streaming parser in LCG-sized chunks, parse each `data:` JSON
payload with json.loads, and fold id+score.

Event N (0-indexed): "id: N\\n" + "data: {payload}\\n" + "\\n" where
payload = {"id":N,"v":"t{N%1000}","score":(N*37)%100000} (compact, no spaces).
Chunk sizes: LCG32 seed 12345, a=1664525, c=1013904223, size=1+(next()%113).
Parser: buffer string + start offset; append chunk; repeatedly find "\\n\\n"
from start; parse the data: payload; h=(h*31+id+score)%1000003, count++.
Compaction: after a chunk, if start>65536: buffer=buffer[start:], start=0.
At the end, flush any remaining non-empty event.

Run:   python main.py

Expected output (two lines):
300000
150657
"""

import json

EVENTS = 300_000
MOD = 1_000_003
COMPACT_AT = 65_536


def build_text():
    parts = []
    for n in range(EVENTS):
        score = (n * 37) % 100000
        payload = '{"id":' + str(n) + ',"v":"t' + str(n % 1000) + '","score":' + str(score) + "}"
        parts.append("id: " + str(n) + "\n" + "data: " + payload + "\n\n")
    return "".join(parts)


def main():
    text = build_text()
    text_len = len(text)

    h = 0
    count = 0
    buf = ""
    start = 0
    pos = 0
    state = 12345

    while pos < text_len:
        state = (state * 1664525 + 1013904223) & 0xFFFFFFFF
        size = 1 + (state % 113)
        if pos + size > text_len:
            size = text_len - pos
        buf += text[pos:pos + size]
        pos += size

        while True:
            idx = buf.find("\n\n", start)
            if idx < 0:
                break
            event = buf[start:idx]
            d = event.find("data: ")
            payload = event[d + 6:]
            ev = json.loads(payload)
            h = (h * 31 + ev["id"] + ev["score"]) % MOD
            count += 1
            start = idx + 2

        if start > COMPACT_AT:
            buf = buf[start:]
            start = 0

    if start < len(buf):
        event = buf[start:]
        d = event.find("data: ")
        payload = event[d + 6:]
        ev = json.loads(payload)
        h = (h * 31 + ev["id"] + ev["score"]) % MOD
        count += 1

    print(count)
    print(h)


if __name__ == "__main__":
    main()
