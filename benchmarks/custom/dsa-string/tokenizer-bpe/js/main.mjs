const TEXT_BYTES = 300000;
const MERGES = 64;
const MOD = 1000003;

const WORDS = [
    "time", "year", "work", "home", "over", "under", "river", "stone",
    "forest", "mountain", "garden", "silver", "golden", "winter",
    "summer", "spring", "autumn", "morning", "evening", "window",
    "village", "planet", "harbor", "meadow", "breeze", "cloud", "storm",
    "thunder", "lightning", "rainbow", "sunshine", "moonlight",
    "starlight", "firefly", "butterfly", "dragonfly", "ladybug",
    "grasshopper", "caterpillar", "honeybee", "dragon", "phoenix",
    "unicorn", "griffin", "wizard", "knight", "warrior", "healer",
    "archer", "rogue", "bard", "monk", "priest", "temple", "castle",
    "tower", "bridge", "tunnel", "canyon", "valley", "desert", "oasis",
    "island", "lagoon",
];

// LCG32 held as an unsigned 32-bit JS number: Math.imul wraps to 32 bits,
// >>> 0 reinterpretation back to unsigned gives the same stream as the
// masked-64-bit arithmetic in the other entries.
function lcgNext(state) {
    return (Math.imul(state, 1664525) + 1013904223) >>> 0;
}

// Text: LCG32 seed 4242; append WORDS[next() % 64] + " " until the byte
// length reaches TEXT_BYTES (the final word may overshoot).
let state = 4242;
const text = [];
while (text.length < TEXT_BYTES) {
    state = lcgNext(state);
    const word = WORDS[state % 64];
    for (let j = 0; j < word.length; ++j) {
        text.push(word.charCodeAt(j));
    }
    text.push(32);
}

// Fixed merge table: LCG32 seed 777 picks a word, then a position inside
// it; the pair is the two bytes at that position. Rank r creates token
// id 256 + r. (See README for why this differs from the naive
// next() % (256 + r) draw.)
state = 777;
const pairA = [];
const pairB = [];
for (let r = 0; r < MERGES; ++r) {
    state = lcgNext(state);
    const word = WORDS[state % 64];
    state = lcgNext(state);
    const pos = state % (word.length - 1);
    pairA.push(word.charCodeAt(pos));
    pairB.push(word.charCodeAt(pos + 1));
}

// Encode: token ids start as the text bytes; one left-to-right pass per
// rank merges every non-overlapping occurrence of the pair.
let toks = text.slice();
let mergedTotal = 0;
for (let r = 0; r < MERGES; ++r) {
    const a = pairA[r];
    const b = pairB[r];
    const newId = 256 + r;
    const out = [];
    const n = toks.length;
    let i = 0;
    while (i < n) {
        if (i + 1 < n && toks[i] === a && toks[i + 1] === b) {
            out.push(newId);
            i += 2;
            ++mergedTotal;
        } else {
            out.push(toks[i]);
            ++i;
        }
    }
    toks = out;
}

// Fold the encoded ids.
let h = 0;
for (let i = 0; i < toks.length; ++i) {
    h = (h * 31 + toks[i]) % MOD;
}

// Decode by iterative expansion over an explicit stack, then fold both
// byte sequences and compare them (and the bytes themselves).
const decoded = [];
const stack = new Int32Array(2 * toks.length + 64);
let sp = 0;
for (let t = 0; t < toks.length; ++t) {
    stack[sp] = toks[t];
    ++sp;
    while (sp > 0) {
        --sp;
        const x = stack[sp];
        if (x < 256) {
            decoded.push(x);
        } else {
            stack[sp] = pairB[x - 256];
            ++sp;
            stack[sp] = pairA[x - 256];
            ++sp;
        }
    }
}

let decodedMatch = 1;
let hText = 0;
let hDecoded = 0;
if (decoded.length !== text.length) {
    decodedMatch = 0;
} else {
    for (let i = 0; i < text.length; ++i) {
        hText = (hText * 31 + text[i]) % MOD;
        hDecoded = (hDecoded * 31 + decoded[i]) % MOD;
        if (text[i] !== decoded[i]) decodedMatch = 0;
    }
    if (hText !== hDecoded) decodedMatch = 0;
}

console.log(toks.length);
console.log(h);
console.log(mergedTotal);
console.log(decodedMatch);
