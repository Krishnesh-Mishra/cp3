COUNT = 200_000
MOD = 65521
MASK = (1 << 64) - 1


def xs_next(x):
    y = x
    y ^= (y << 13) & MASK
    y ^= y >> 7
    y ^= (y << 17) & MASK
    return y & MASK


def norm(v):
    return ((v % MOD) + MOD) % MOD


# Hand-written parse of the integer part only: optional '-' (45), then
# digits (48..57) until '.' (46). No library conversion is used.
def parse_int_hand(codes):
    idx = 0
    sign = 1
    if codes[idx] == 45:
        sign = -1
        idx += 1
    v = 0
    while idx < len(codes) and codes[idx] != 46:
        v = v * 10 + (codes[idx] - 48)
        idx += 1
    return sign * v


# Hand-written parse in integer thousandths: sign * (intPart * 1000 + frac),
# where the exactly three fractional digits form frac (e.g. 007 -> 7).
def parse_thousandths_hand(codes):
    idx = 0
    sign = 1
    if codes[idx] == 45:
        sign = -1
        idx += 1
    int_part = 0
    while idx < len(codes) and codes[idx] != 46:
        int_part = int_part * 10 + (codes[idx] - 48)
        idx += 1
    idx += 1  # skip '.'
    frac = 0
    while idx < len(codes):
        frac = frac * 10 + (codes[idx] - 48)
        idx += 1
    return sign * (int_part * 1000 + frac)


# Hand-written format of a thousandths value back to codes by divmod:
# optional '-', integer digits via a reversed buffer, '.', then three
# zero-padded fractional digits. Writes into buf, returns its length.
def format_back(v, buf):
    length = 0
    neg = v < 0
    mag = v
    if neg:
        mag = -v
    if neg:
        buf[length] = 45
        length += 1
    int_part = mag // 1000
    frac_part = mag % 1000
    if int_part == 0:
        buf[length] = 48
        length += 1
    else:
        rev = [0, 0, 0, 0, 0, 0, 0, 0]
        rev_len = 0
        t = int_part
        while t > 0:
            rev[rev_len] = 48 + (t % 10)
            rev_len += 1
            t //= 10
        k = rev_len - 1
        while k >= 0:
            buf[length] = rev[k]
            length += 1
            k -= 1
    buf[length] = 46
    length += 1
    buf[length] = 48 + frac_part // 100
    length += 1
    buf[length] = 48 + (frac_part // 10) % 10
    length += 1
    buf[length] = 48 + frac_part % 10
    length += 1
    return length


def main():
    entries = []
    r = 1357
    for _i in range(COUNT):
        r = xs_next(r)
        neg = (r % 4) == 0
        r = xs_next(r)
        int_part = r % 100000
        r = xs_next(r)
        frac_part = r % 1000
        codes = []
        if neg:
            codes.append(45)
        if int_part == 0:
            codes.append(48)
        else:
            rev = [0, 0, 0, 0, 0, 0, 0, 0]
            rev_len = 0
            t = int_part
            while t > 0:
                rev[rev_len] = 48 + (t % 10)
                rev_len += 1
                t //= 10
            k = rev_len - 1
            while k >= 0:
                codes.append(rev[k])
                k -= 1
        codes.append(46)
        codes.append(48 + frac_part // 100)
        codes.append(48 + (frac_part // 10) % 10)
        codes.append(48 + frac_part % 10)
        entries.append(codes)

    total = 0
    fmt_buf = [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]
    for codes in entries:
        vi = parse_int_hand(codes)
        total = (total * 31 + norm(vi)) % MOD
        vt = parse_thousandths_hand(codes)
        total = (total * 31 + norm(vt)) % MOD
        flen = format_back(vt, fmt_buf)
        for k in range(flen):
            total = (total * 31 + fmt_buf[k]) % MOD
    print(COUNT)
    print(total)


if __name__ == "__main__":
    main()
