const WORDS = 20000;
const MOD = 65521;
const MASK64 = 0xFFFFFFFFFFFFFFFFn;

function xs_next(x) {
    x ^= (x << 13n) & MASK64;
    x ^= x >> 7n;
    x ^= (x << 17n) & MASK64;
    return x & MASK64;
}

// Uniform representation: the text is a code array (one numeric code per
// character), built word by word with a single space code 32 between
// words. No string is ever materialised; split/join/replace/indexOf
// below are hand-written loops over these code arrays.
function build() {
    let r = 12345n;
    const text = [];
    for (let w = 0; w < WORDS; ++w) {
        if (w > 0) text.push(32);
        r = xs_next(r);
        const len = 3 + Number(r % 8n);
        for (let j = 0; j < len; ++j) {
            r = xs_next(r);
            text.push(97 + Number(r % 26n));
        }
    }
    return text;
}

const text = build();
let total = 0;

// split: hand scan on space code 32; parts are the maximal runs
// between spaces (single spaces, so no empty parts). Record each
// part's start/length and fold len, first code, last code.
const starts = [];
const lens = [];
const n = text.length;
let i = 0;
while (i < n) {
    if (text[i] === 32) {
        ++i;
        continue;
    }
    const start = i;
    while (i < n && text[i] !== 32) ++i;
    const len = i - start;
    starts.push(start);
    lens.push(len);
    total = (total * 31 + len) % MOD;
    total = (total * 31 + text[start]) % MOD;
    total = (total * 31 + text[start + len - 1]) % MOD;
}
const parts = starts.length;

// join: hand copy of the parts into a new code array with '-'
// code 45 between parts; fold the joined length, then every code.
const joined = [];
for (let p = 0; p < parts; ++p) {
    if (p > 0) joined.push(45);
    for (let k = 0; k < lens[p]; ++k) {
        joined.push(text[starts[p] + k]);
    }
}
total = (total * 31 + joined.length) % MOD;
for (const c of joined) {
    total = (total * 31 + c) % MOD;
}

// indexOf on the ORIGINAL text array: hand search for the pattern
// codes [116, 104, 101] ("the"), counting overlapping occurrences.
// Fold the first index (-1 folds as 0), then the count.
let first = -1;
let count = 0;
i = 0;
while (i + 3 <= n) {
    if (text[i] === 116 && text[i + 1] === 104 && text[i + 2] === 101) {
        if (first === -1) first = i;
        ++count;
    }
    ++i;
}
total = (total * 31 + (first >= 0 ? first : 0)) % MOD;
total = (total * 31 + count) % MOD;

// replace: hand rewrite of code 101 ('e') to 69 ('E') in the joined
// array in place, counting replacements; fold the count, then roll
// every code of the replaced array into the total.
let repl = 0;
for (let j = 0; j < joined.length; ++j) {
    if (joined[j] === 101) {
        joined[j] = 69;
        ++repl;
    }
}
total = (total * 31 + repl) % MOD;
for (const c of joined) {
    total = (total * 31 + c) % MOD;
}

console.log(parts);
console.log(total);
