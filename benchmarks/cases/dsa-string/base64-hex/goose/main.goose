import std;

// base64-hex (goose entry) -- hand hex encode, hand base64 encode, tail
// padding and hand base64 decode over LEN bytes from xorshift64 seeded
// with 11223. No library base64/hex codec is used anywhere. The
// base64 alphabet is a flat i64 array of ASCII codes, in order.

const LEN: i64 = 300003;
const MOD: i64 = 65521;

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

fn main() {
    var bytes: i64[>..] = [];
    var state: u64 = 11223;
    for i in LEN {
        state = xs_next(state);
        bytes.push((state % 256) as i64);
    }

    // Alphabet "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
    // as flat ASCII codes.
    var alphabetCodes: i64[64] = [
        65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80,
        81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 97, 98, 99, 100, 101, 102,
        103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116,
        117, 118, 119, 120, 121, 122, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57,
        43, 47,
    ];

    var total: i64 = 0;

    // Phase 1: hex. The hex table is "0123456789abcdef"; digit d is
    // table[d]. Fold each digit value (hi, then lo) itself, 0..15.
    for i in LEN {
        let b: i64 = bytes[i];
        let hi: i64 = b / 16;
        let lo: i64 = b % 16;
        total = (total * 31 + hi) % MOD;
        total = (total * 31 + lo) % MOD;
    }

    // Phase 2: base64 encode triples. Fold each alphabet code (ASCII)
    // in order; LEN is divisible by 3, so there are no '=' pads here.
    var i: i64 = 0;
    while i < LEN {
        let b0: i64 = bytes[i];
        let b1: i64 = bytes[i + 1];
        let b2: i64 = bytes[i + 2];
        let n: i64 = (b0 << 16) | (b1 << 8) | b2;
        let idx0: i64 = (n >> 18) & 63;
        let idx1: i64 = (n >> 12) & 63;
        let idx2: i64 = (n >> 6) & 63;
        let idx3: i64 = n & 63;
        total = (total * 31 + alphabetCodes[idx0]) % MOD;
        total = (total * 31 + alphabetCodes[idx1]) % MOD;
        total = (total * 31 + alphabetCodes[idx2]) % MOD;
        total = (total * 31 + alphabetCodes[idx3]) % MOD;
        i += 3;
    }

    // Phase 3: tail padding. Missing bytes are zero for the index
    // computation; pad positions fold '=' (61) instead of a code.
    let n1: i64 = 200 << 16;
    let t0: i64 = (n1 >> 18) & 63;
    let t1: i64 = (n1 >> 12) & 63;
    total = (total * 31 + alphabetCodes[t0]) % MOD;
    total = (total * 31 + alphabetCodes[t1]) % MOD;
    total = (total * 31 + 61) % MOD;
    total = (total * 31 + 61) % MOD;

    let n2: i64 = (200 << 16) | (201 << 8);
    let u0: i64 = (n2 >> 18) & 63;
    let u1: i64 = (n2 >> 12) & 63;
    let u2: i64 = (n2 >> 6) & 63;
    total = (total * 31 + alphabetCodes[u0]) % MOD;
    total = (total * 31 + alphabetCodes[u1]) % MOD;
    total = (total * 31 + alphabetCodes[u2]) % MOD;
    total = (total * 31 + 61) % MOD;

    // Phase 4: hand-decode. Regenerate the Phase 2 indices from the
    // bytes identically, decode each triple back to bytes, fold them.
    var j: i64 = 0;
    while j < LEN {
        let b0: i64 = bytes[j];
        let b1: i64 = bytes[j + 1];
        let b2: i64 = bytes[j + 2];
        let n: i64 = (b0 << 16) | (b1 << 8) | b2;
        let idx0: i64 = (n >> 18) & 63;
        let idx1: i64 = (n >> 12) & 63;
        let idx2: i64 = (n >> 6) & 63;
        let idx3: i64 = n & 63;
        let d0: i64 = (idx0 << 2) | (idx1 >> 4);
        let d1: i64 = ((idx1 & 15) << 4) | (idx2 >> 2);
        let d2: i64 = ((idx2 & 3) << 6) | idx3;
        total = (total * 31 + d0) % MOD;
        total = (total * 31 + d1) % MOD;
        total = (total * 31 + d2) % MOD;
        j += 3;
    }

    print(LEN);
    print(total);
}
