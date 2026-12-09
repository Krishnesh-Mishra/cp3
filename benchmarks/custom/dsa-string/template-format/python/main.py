# template-format (python entry) -- hand-written template formatter over
# integer codes: records from xorshift64 seeded with 13579 are substituted
# into the template code array by scanning for '{' (123) ... '}' (125),
# hand-comparing the placeholder name codes to the known key code arrays,
# and appending hand-formatted value codes to an output code array. No
# library string substitution/format function is used anywhere.
#
# Run:    python main.py

RECORDS = 20000
MOD = 65521
MASK = (1 << 64) - 1

# Template codes for:
# user={name} score={score} ratio={ratio} ok={ok} items={items}
TEMPLATE = [
    117, 115, 101, 114, 61, 123, 110, 97, 109, 101, 125, 32,
    115, 99, 111, 114, 101, 61, 123, 115, 99, 111, 114, 101, 125, 32,
    114, 97, 116, 105, 111, 61, 123, 114, 97, 116, 105, 111, 125, 32,
    111, 107, 61, 123, 111, 107, 125, 32,
    105, 116, 101, 109, 115, 61, 123, 105, 116, 101, 109, 115, 125,
]
KEY_NAME = [110, 97, 109, 101]
KEY_SCORE = [115, 99, 111, 114, 101]
KEY_RATIO = [114, 97, 116, 105, 111]
KEY_OK = [111, 107]
KEY_ITEMS = [105, 116, 101, 109, 115]


def xs_next(x):
    y = x
    y ^= (y << 13) & MASK
    y ^= y >> 7
    y ^= (y << 17) & MASK
    return y & MASK


# Hand-written decimal formatting by divmod: digits via a reversed buffer,
# no leading zeros except 0 itself. Writes into out at out_len, returns
# the new length.
def append_decimal(out, out_len, value):
    if value == 0:
        out[out_len] = 48
        return out_len + 1
    rev = [0, 0, 0, 0, 0, 0, 0, 0]
    rev_len = 0
    t = value
    while t > 0:
        rev[rev_len] = 48 + (t % 10)
        rev_len += 1
        t //= 10
    k = rev_len - 1
    while k >= 0:
        out[out_len] = rev[k]
        out_len += 1
        k -= 1
    return out_len


# Hand comparison of a_len codes in a against b_len codes in b.
def equal_codes(a, a_len, b, b_len):
    if a_len != b_len:
        return False
    i = 0
    while i < a_len:
        if a[i] != b[i]:
            return False
        i += 1
    return True


def main():
    state = 13579
    total = 0
    out = [0] * 128
    for _rec in range(RECORDS):
        name_codes = [0] * 5
        for j in range(5):
            state = xs_next(state)
            name_codes[j] = 97 + (state % 26)
        state = xs_next(state)
        score = state % 100000
        state = xs_next(state)
        ratio_thousandths = state % 100000
        state = xs_next(state)
        ok = (state % 2) == 0
        items = [0] * 3
        for j in range(3):
            state = xs_next(state)
            items[j] = state % 1000

        out_len = 0
        template_len = len(TEMPLATE)
        ti = 0
        while ti < template_len:
            code = TEMPLATE[ti]
            if code != 123:
                out[out_len] = code
                out_len += 1
                ti += 1
            else:
                ti += 1  # skip '{'
                ph = [0] * 8
                ph_len = 0
                while ti < template_len and TEMPLATE[ti] != 125:
                    ph[ph_len] = TEMPLATE[ti]
                    ph_len += 1
                    ti += 1
                ti += 1  # skip '}'
                if equal_codes(ph, ph_len, KEY_NAME, 4):
                    j = 0
                    while j < 5:
                        out[out_len] = name_codes[j]
                        out_len += 1
                        j += 1
                elif equal_codes(ph, ph_len, KEY_SCORE, 5):
                    out_len = append_decimal(out, out_len, score)
                elif equal_codes(ph, ph_len, KEY_RATIO, 5):
                    int_part = ratio_thousandths // 1000
                    frac = ratio_thousandths % 1000
                    out_len = append_decimal(out, out_len, int_part)
                    out[out_len] = 46
                    out_len += 1
                    out[out_len] = 48 + frac // 100
                    out_len += 1
                    out[out_len] = 48 + (frac // 10) % 10
                    out_len += 1
                    out[out_len] = 48 + frac % 10
                    out_len += 1
                elif equal_codes(ph, ph_len, KEY_OK, 2):
                    if ok:
                        out[out_len] = 116
                        out_len += 1
                        out[out_len] = 114
                        out_len += 1
                        out[out_len] = 117
                        out_len += 1
                        out[out_len] = 101
                        out_len += 1
                    else:
                        out[out_len] = 102
                        out_len += 1
                        out[out_len] = 97
                        out_len += 1
                        out[out_len] = 108
                        out_len += 1
                        out[out_len] = 115
                        out_len += 1
                        out[out_len] = 101
                        out_len += 1
                elif equal_codes(ph, ph_len, KEY_ITEMS, 5):
                    out[out_len] = 91
                    out_len += 1
                    out_len = append_decimal(out, out_len, items[0])
                    out[out_len] = 44
                    out_len += 1
                    out[out_len] = 32
                    out_len += 1
                    out_len = append_decimal(out, out_len, items[1])
                    out[out_len] = 44
                    out_len += 1
                    out[out_len] = 32
                    out_len += 1
                    out_len = append_decimal(out, out_len, items[2])
                    out[out_len] = 93
                    out_len += 1

        total = (total * 31 + out_len) % MOD
        i = 0
        while i < out_len:
            total = (total * 31 + out[i]) % MOD
            i += 1

    print(RECORDS)
    print(total)


if __name__ == "__main__":
    main()
