// k-nucleotide (rust entry) -- deterministic k-mer counting over a
// generated base sequence. Counts live in a hand-written array indexed
// by the base-4 code of each k-mer; no standard-library hash table is used.
//
// Build:  rustc --target x86_64-pc-windows-gnu -C opt-level=3 -o k-nucleotide.exe main.rs
// Run:    k-nucleotide.exe
//
// Expected output: 200000 then 32755.

const LEN: i64 = 200_000;
const MOD: i64 = 65521;

fn xs_next(x: u64) -> u64 {
    let mut y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    y
}

fn main() {
    let mut r: u64 = 99991;
    let mut seq: Vec<i64> = vec![0; LEN as usize];
    for i in 0..LEN {
        r = xs_next(r);
        seq[i as usize] = (r % 4) as i64;
    }

    let mut total: i64 = 0;
    for k in 1..=4i64 {
        let mut size: i64 = 1;
        for _t0 in 0..k {
            size = size * 4;
        }
        let mut counts: Vec<i64> = vec![0; size as usize];
        let mut pos: i64 = 0;
        while pos <= LEN - k {
            let mut idx: i64 = 0;
            let mut t: i64 = 0;
            while t < k {
                idx = idx * 4 + seq[(pos + t) as usize];
                t += 1;
            }
            counts[idx as usize] += 1;
            pos += 1;
        }
        let mut max_idx: i64 = 0;
        let mut max_count: i64 = 0;
        for s_idx in 0..size {
            if counts[s_idx as usize] > max_count {
                max_count = counts[s_idx as usize];
                max_idx = s_idx;
            }
        }
        for f in 0..size {
            total = (total * 31 + (counts[f as usize] % MOD)) % MOD;
        }
        total = (total * 31 + max_idx) % MOD;
        total = (total * 31 + (max_count % MOD)) % MOD;
    }

    println!("{LEN}\n{total}");
}
