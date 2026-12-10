# prompt-context-builder (python entry) -- simulated chat prompt context:
# an 8192-character system string, a sliding window of at most 400 messages
# (oldest evicted with pop(0)), and every 25 steps a hand-written
# serialization of the whole context built from a parts list plus join.
# The escape rule is backslash -> "\\" first, then quote -> "\"; no JSON
# library is used for serialization. Same workload and output as every
# other entry (see the case README).
#
# Run:    python main.py

SYSTEM_LEN = 8192
WINDOW = 400
STEPS = 30000
MOD = 1000000007


def escape_text(s):
    return s.replace("\\", "\\\\").replace('"', '\\"')


def build_system():
    parts = []
    for i in range(SYSTEM_LEN):
        parts.append(chr(32 + ((i * 31) % 95)))
    return "".join(parts)


def main():
    system = build_system()
    window = []
    total = 0
    for s in range(STEPS):
        start = (s * 7919) % (SYSTEM_LEN - 512)
        tool_len = 128 + (s % 128)
        tool_parts = []
        for j in range(tool_len):
            tool_parts.append(chr(32 + (((s * 131 + j * 17) % 95))))
        message = system[start:start + 512] + "|" + "".join(tool_parts)
        window.append(message)
        if len(window) > WINDOW:
            window.pop(0)
        if s % 25 == 24:
            parts = ['{"system":"', escape_text(system), '","messages":[']
            for idx, m in enumerate(window):
                if idx > 0:
                    parts.append(",")
                parts.append('"')
                parts.append(escape_text(m))
                parts.append('"')
            parts.append("]}")
            text = "".join(parts)
            total = (total + len(text) * 31 + ord(text[0]) + ord(text[-1])) % MOD
    print(total)


if __name__ == "__main__":
    main()
