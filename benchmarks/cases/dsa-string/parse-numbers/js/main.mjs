const COUNT = 200_000;
const MOD = 65521;
// BigInt only for the full u64 RNG state; codes and values are Numbers.
const MASK = 0xFFFFFFFFFFFFFFFFn;

function xs_next(x) {
    let y = x;
    y ^= (y << 13n) & MASK;
    y ^= y >> 7n;
    y ^= (y << 17n) & MASK;
    return y & MASK;
}

function norm(v) {
    return ((v % MOD) + MOD) % MOD;
}

// Hand-written parse of the integer part only: optional '-' (45), then
// digits (48..57) until '.' (46). No library conversion is used.
function parseIntHand(codes) {
    let idx = 0;
    let sign = 1;
    if (codes[idx] === 45) {
        sign = -1;
        idx += 1;
    }
    let v = 0;
    while (idx < codes.length && codes[idx] !== 46) {
        v = v * 10 + (codes[idx] - 48);
        idx += 1;
    }
    return sign * v;
}

// Hand-written parse in integer thousandths: sign * (intPart * 1000 + frac),
// where the exactly three fractional digits form frac (e.g. 007 -> 7).
function parseThousandthsHand(codes) {
    let idx = 0;
    let sign = 1;
    if (codes[idx] === 45) {
        sign = -1;
        idx += 1;
    }
    let intPart = 0;
    while (idx < codes.length && codes[idx] !== 46) {
        intPart = intPart * 10 + (codes[idx] - 48);
        idx += 1;
    }
    idx += 1; // skip '.'
    let frac = 0;
    while (idx < codes.length) {
        frac = frac * 10 + (codes[idx] - 48);
        idx += 1;
    }
    return sign * (intPart * 1000 + frac);
}

// Hand-written format of a thousandths value back to codes by divmod:
// optional '-', integer digits via a reversed buffer, '.', then three
// zero-padded fractional digits. Writes into buf, returns its length.
function formatBack(v, buf) {
    let len = 0;
    const neg = v < 0;
    let mag = v;
    if (neg) mag = -v;
    if (neg) {
        buf[len] = 45;
        len += 1;
    }
    const intPart = Math.trunc(mag / 1000);
    const fracPart = mag % 1000;
    if (intPart === 0) {
        buf[len] = 48;
        len += 1;
    } else {
        const rev = [0, 0, 0, 0, 0, 0, 0, 0];
        let revLen = 0;
        let t = intPart;
        while (t > 0) {
            rev[revLen] = 48 + (t % 10);
            revLen += 1;
            t = Math.trunc(t / 10);
        }
        for (let k = revLen - 1; k >= 0; k -= 1) {
            buf[len] = rev[k];
            len += 1;
        }
    }
    buf[len] = 46;
    len += 1;
    buf[len] = 48 + Math.trunc(fracPart / 100);
    len += 1;
    buf[len] = 48 + Math.trunc(fracPart / 10) % 10;
    len += 1;
    buf[len] = 48 + (fracPart % 10);
    len += 1;
    return len;
}

const entries = [];
let r = 1357n;
for (let i = 0; i < COUNT; ++i) {
    r = xs_next(r);
    const neg = (r % 4n) === 0n;
    r = xs_next(r);
    const intPart = Number(r % 100000n);
    r = xs_next(r);
    const fracPart = Number(r % 1000n);
    const codes = [];
    if (neg) codes.push(45);
    if (intPart === 0) {
        codes.push(48);
    } else {
        const rev = [0, 0, 0, 0, 0, 0, 0, 0];
        let revLen = 0;
        let t = intPart;
        while (t > 0) {
            rev[revLen] = 48 + (t % 10);
            revLen += 1;
            t = Math.trunc(t / 10);
        }
        for (let k = revLen - 1; k >= 0; k -= 1) {
            codes.push(rev[k]);
        }
    }
    codes.push(46);
    codes.push(48 + Math.trunc(fracPart / 100));
    codes.push(48 + Math.trunc(fracPart / 10) % 10);
    codes.push(48 + (fracPart % 10));
    entries.push(codes);
}

let total = 0;
const fmtBuf = [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0];
for (let i = 0; i < COUNT; ++i) {
    const codes = entries[i];
    const vi = parseIntHand(codes);
    total = (total * 31 + norm(vi)) % MOD;
    const vt = parseThousandthsHand(codes);
    total = (total * 31 + norm(vt)) % MOD;
    const flen = formatBack(vt, fmtBuf);
    for (let k = 0; k < flen; ++k) {
        total = (total * 31 + fmtBuf[k]) % MOD;
    }
}
console.log(COUNT);
console.log(total);
