const LEN = 200_000;
const PASSES = 4;
const MOD = 65_521;
const MASK64 = 0xFFFFFFFFFFFFFFFFn;

function xs_next(x) {
    let y = x;
    y ^= (y << 13n) & MASK64;
    y ^= y >> 7n;
    y ^= (y << 17n) & MASK64;
    return y & MASK64;
}

function generate() {
    const codes = new Array(LEN);
    let r = 777777n;
    for (let i = 0; i < LEN; ++i) {
        r = xs_next(r);
        codes[i] = Number(r % 256n);
    }
    return codes;
}

function upper(c) {
    if (c >= 97 && c <= 122) {
        return c - 32;
    } else if (c >= 224 && c <= 254 && c !== 247) {
        return c - 32;
    } else if (c === 255) {
        return 255;
    } else {
        return c;
    }
}

function foldPass(codes, total0) {
    let total = total0;
    let changed = 0;
    for (let i = 0; i < LEN; ++i) {
        const c = codes[i];
        const up = upper(c);
        if (up !== c) {
            changed += 1;
        }
        total = (total * 31 + up) % MOD;
    }
    total = (total * 31 + changed) % MOD;
    return total;
}

const codes = generate();
let total = 0;
for (let pass = 0; pass < PASSES; ++pass) {
    total = foldPass(codes, total);
}
console.log(LEN);
console.log(total);
