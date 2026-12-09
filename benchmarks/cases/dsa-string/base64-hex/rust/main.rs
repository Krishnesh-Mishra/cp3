// base64-hex (rust entry) -- hand hex encode, hand base64 encode, tail
// padding and hand base64 decode over LEN bytes from xorshift64 seeded
// with 11223. No library base64/hex codec is used anywhere.
//
// Build:  rustc -C opt-level=3 -o base64-hex.exe main.rs
// Run:    base64-hex.exe

const LEN: i64 = 300003;
const MOD: i64 = 65521;
const ALPHABET: &[u8; 64] =
    b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

fn xs_next(mut x: u64) -> u64 {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    x
}

fn main() {
    let mut bytes: Vec<i64> = Vec::with_capacity(LEN as usize);
    let mut state: u64 = 11223;
    for _i in 0..LEN {
        state = xs_next(state);
        bytes.push((state % 256) as i64);
    }

    let mut total: i64 = 0;

    // Phase 1: hex. The hex table is "0123456789abcdef"; digit d is
    // table[d]. Fold each digit value (hi, then lo) itself, 0..15.
    for i in 0..LEN {
        let b = bytes[i as usize];
        let hi = b / 16;
        let lo = b % 16;
        total = (total * 31 + hi) % MOD;
        total = (total * 31 + lo) % MOD;
    }

    // Phase 2: base64 encode triples. Fold each alphabet code (ASCII)
    // in order; LEN is divisible by 3, so there are no '=' pads here.
    let mut i: i64 = 0;
    while i < LEN {
        let b0 = bytes[i as usize];
        let b1 = bytes[(i + 1) as usize];
        let b2 = bytes[(i + 2) as usize];
        let n = (b0 << 16) | (b1 << 8) | b2;
        let idx0 = (n >> 18) & 63;
        let idx1 = (n >> 12) & 63;
        let idx2 = (n >> 6) & 63;
        let idx3 = n & 63;
        total = (total * 31 + ALPHABET[idx0 as usize] as i64) % MOD;
        total = (total * 31 + ALPHABET[idx1 as usize] as i64) % MOD;
        total = (total * 31 + ALPHABET[idx2 as usize] as i64) % MOD;
        total = (total * 31 + ALPHABET[idx3 as usize] as i64) % MOD;
        i += 3;
    }

    // Phase 3: tail padding. Missing bytes are zero for the index
    // computation; pad positions fold '=' (61) instead of a code.
    {
        let n1: i64 = 200 << 16;
        let t0 = (n1 >> 18) & 63;
        let t1 = (n1 >> 12) & 63;
        total = (total * 31 + ALPHABET[t0 as usize] as i64) % MOD;
        total = (total * 31 + ALPHABET[t1 as usize] as i64) % MOD;
        total = (total * 31 + 61) % MOD;
        total = (total * 31 + 61) % MOD;
    }
    {
        let n2: i64 = (200 << 16) | (201 << 8);
        let t0 = (n2 >> 18) & 63;
        let t1 = (n2 >> 12) & 63;
        let t2 = (n2 >> 6) & 63;
        total = (total * 31 + ALPHABET[t0 as usize] as i64) % MOD;
        total = (total * 31 + ALPHABET[t1 as usize] as i64) % MOD;
        total = (total * 31 + ALPHABET[t2 as usize] as i64) % MOD;
        total = (total * 31 + 61) % MOD;
    }

    // Phase 4: hand-decode. Regenerate the Phase 2 indices from the
    // bytes identically, decode each triple back to bytes, fold them.
    let mut j: i64 = 0;
    while j < LEN {
        let b0 = bytes[j as usize];
        let b1 = bytes[(j + 1) as usize];
        let b2 = bytes[(j + 2) as usize];
        let n = (b0 << 16) | (b1 << 8) | b2;
        let idx0 = (n >> 18) & 63;
        let idx1 = (n >> 12) & 63;
        let idx2 = (n >> 6) & 63;
        let idx3 = n & 63;
        let d0 = (idx0 << 2) | (idx1 >> 4);
        let d1 = ((idx1 & 15) << 4) | (idx2 >> 2);
        let d2 = ((idx2 & 3) << 6) | idx3;
        total = (total * 31 + d0) % MOD;
        total = (total * 31 + d1) % MOD;
        total = (total * 31 + d2) % MOD;
        j += 3;
    }

    println!("{LEN}\n{total}");
}
