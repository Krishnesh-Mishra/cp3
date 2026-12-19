// template-format (js entry) -- hand-written template formatter over
// integer codes: records from xorshift64 seeded with 13579 are substituted
// into the template code array by scanning for '{' (123) ... '}' (125),
// hand-comparing the placeholder name codes to the known key code arrays,
// and appending hand-formatted value codes to an output code array. No
// library string substitution/format function is used anywhere; the
// xorshift64 stream is kept in BigInt, as in the other entries, because
// JS bitwise operators are 32-bit.
//
// Run:    node main.mjs

const RECORDS = 20000;
const MOD = 65521;
// BigInt only for the full u64 RNG state; codes and values are Numbers.
const MASK = 0xFFFFFFFFFFFFFFFFn;

// Template codes for:
// user={name} score={score} ratio={ratio} ok={ok} items={items}
const TEMPLATE = [
    117, 115, 101, 114, 61, 123, 110, 97, 109, 101, 125, 32,
    115, 99, 111, 114, 101, 61, 123, 115, 99, 111, 114, 101, 125, 32,
    114, 97, 116, 105, 111, 61, 123, 114, 97, 116, 105, 111, 125, 32,
    111, 107, 61, 123, 111, 107, 125, 32,
    105, 116, 101, 109, 115, 61, 123, 105, 116, 101, 109, 115, 125,
];
const KEY_NAME = [110, 97, 109, 101];
const KEY_SCORE = [115, 99, 111, 114, 101];
const KEY_RATIO = [114, 97, 116, 105, 111];
const KEY_OK = [111, 107];
const KEY_ITEMS = [105, 116, 101, 109, 115];

function xs_next(x) {
    let y = x;
    y ^= (y << 13n) & MASK;
    y ^= y >> 7n;
    y ^= (y << 17n) & MASK;
    return y & MASK;
}

// Hand-written decimal formatting by divmod: digits via a reversed buffer,
// no leading zeros except 0 itself. Writes into out at outLen, returns
// the new length.
function appendDecimal(out, outLen, value) {
    if (value === 0) {
        out[outLen] = 48;
        return outLen + 1;
    }
    const rev = [0, 0, 0, 0, 0, 0, 0, 0];
    let revLen = 0;
    let t = value;
    while (t > 0) {
        rev[revLen] = 48 + (t % 10);
        revLen += 1;
        t = Math.trunc(t / 10);
    }
    let k = revLen - 1;
    while (k >= 0) {
        out[outLen] = rev[k];
        outLen += 1;
        k -= 1;
    }
    return outLen;
}

// Hand comparison of aLen codes in a against bLen codes in b.
function equalCodes(a, aLen, b, bLen) {
    if (aLen !== bLen) {
        return false;
    }
    let i = 0;
    while (i < aLen) {
        if (a[i] !== b[i]) {
            return false;
        }
        i += 1;
    }
    return true;
}

let state = 13579n;
let total = 0;
const out = new Array(128).fill(0);
for (let rec = 0; rec < RECORDS; ++rec) {
    const nameCodes = [0, 0, 0, 0, 0];
    for (let j = 0; j < 5; ++j) {
        state = xs_next(state);
        nameCodes[j] = 97 + Number(state % 26n);
    }
    state = xs_next(state);
    const score = Number(state % 100000n);
    state = xs_next(state);
    const ratioThousandths = Number(state % 100000n);
    state = xs_next(state);
    const ok = (state % 2n) === 0n;
    const items = [0, 0, 0];
    for (let j = 0; j < 3; ++j) {
        state = xs_next(state);
        items[j] = Number(state % 1000n);
    }

    let outLen = 0;
    const templateLen = TEMPLATE.length;
    let ti = 0;
    while (ti < templateLen) {
        const code = TEMPLATE[ti];
        if (code !== 123) {
            out[outLen] = code;
            outLen += 1;
            ti += 1;
        } else {
            ti += 1; // skip '{'
            const ph = [0, 0, 0, 0, 0, 0, 0, 0];
            let phLen = 0;
            while (ti < templateLen && TEMPLATE[ti] !== 125) {
                ph[phLen] = TEMPLATE[ti];
                phLen += 1;
                ti += 1;
            }
            ti += 1; // skip '}'
            if (equalCodes(ph, phLen, KEY_NAME, 4)) {
                let j = 0;
                while (j < 5) {
                    out[outLen] = nameCodes[j];
                    outLen += 1;
                    j += 1;
                }
            } else if (equalCodes(ph, phLen, KEY_SCORE, 5)) {
                outLen = appendDecimal(out, outLen, score);
            } else if (equalCodes(ph, phLen, KEY_RATIO, 5)) {
                const intPart = Math.trunc(ratioThousandths / 1000);
                const frac = ratioThousandths % 1000;
                outLen = appendDecimal(out, outLen, intPart);
                out[outLen] = 46;
                outLen += 1;
                out[outLen] = 48 + Math.trunc(frac / 100);
                outLen += 1;
                out[outLen] = 48 + Math.trunc(frac / 10) % 10;
                outLen += 1;
                out[outLen] = 48 + (frac % 10);
                outLen += 1;
            } else if (equalCodes(ph, phLen, KEY_OK, 2)) {
                if (ok) {
                    out[outLen] = 116;
                    outLen += 1;
                    out[outLen] = 114;
                    outLen += 1;
                    out[outLen] = 117;
                    outLen += 1;
                    out[outLen] = 101;
                    outLen += 1;
                } else {
                    out[outLen] = 102;
                    outLen += 1;
                    out[outLen] = 97;
                    outLen += 1;
                    out[outLen] = 108;
                    outLen += 1;
                    out[outLen] = 115;
                    outLen += 1;
                    out[outLen] = 101;
                    outLen += 1;
                }
            } else if (equalCodes(ph, phLen, KEY_ITEMS, 5)) {
                out[outLen] = 91;
                outLen += 1;
                outLen = appendDecimal(out, outLen, items[0]);
                out[outLen] = 44;
                outLen += 1;
                out[outLen] = 32;
                outLen += 1;
                outLen = appendDecimal(out, outLen, items[1]);
                out[outLen] = 44;
                outLen += 1;
                out[outLen] = 32;
                outLen += 1;
                outLen = appendDecimal(out, outLen, items[2]);
                out[outLen] = 93;
                outLen += 1;
            }
        }
    }

    total = (total * 31 + outLen) % MOD;
    let i = 0;
    while (i < outLen) {
        total = (total * 31 + out[i]) % MOD;
        i += 1;
    }
}

console.log(RECORDS);
console.log(total);
