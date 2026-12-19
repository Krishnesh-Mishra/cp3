"""context-deduplication (python entry) -- 4,000 conversations all assigning
the one 64 KiB PROMPT string; every 100th is mutated to
PROMPT+"|suffix-"+id; rolling hash over every 50th conversation's full
prompt. Output: mutated count, then hash. See ../README.md.

Run:   python main.py

A Python string assignment binds the same str object (refcount only), so
all 4,000 conversations share the one prompt buffer. The mutation
concatenation creates a new str for that one conversation. The
Conversation class is a plain object (no __slots__) so the per-object
__dict__ is part of the honest cost, identical in kind to the other
entries' object shapes.
"""

PROMPT_LEN = 65536
CONVS = 4000
MOD = 1000003


class Conversation:
    def __init__(self, id_, prompt):
        self.id = id_
        self.prompt = prompt


def main():
    prompt = "".join(chr(32 + ((i * 31) % 95)) for i in range(PROMPT_LEN))

    convs = []
    for i in range(CONVS):
        convs.append(Conversation(i, prompt))

    mutated = 0
    for i in range(0, CONVS, 100):
        convs[i].prompt = prompt + "|suffix-" + str(i)
        mutated += 1

    h = 0
    for idx in range(0, CONVS, 50):
        s = convs[idx].prompt
        for ch in s:
            h = (h * 31 + ord(ch)) % MOD

    print(mutated)
    print(h)


if __name__ == "__main__":
    main()
