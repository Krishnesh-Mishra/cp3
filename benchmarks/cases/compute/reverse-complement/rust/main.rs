const LEN: i64 = 200_000;
const MOD: i64 = 65521;

fn xs_next(mut x: u64) -> u64 {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    x
}

fn main() {
    let mut state: u64 = 31337;
    let mut seq: Vec<i64> = Vec::new();
    seq.reserve(LEN as usize);
    for _i in 0..LEN {
        state = xs_next(state);
        seq.push((state % 4) as i64);
    }

    let mut counts: Vec<i64> = vec![0; 4];
    let mut total: i64 = 0;
    let mut pos: i64 = LEN - 1;
    while pos >= 0 {
        let c: i64 = 3 - seq[pos as usize];
        total = (total * 31 + c) % MOD;
        counts[c as usize] += 1;
        pos -= 1;
    }
    for i in 0..4 {
        total = (total * 31 + (counts[i as usize] % MOD)) % MOD;
    }

    println!("{LEN}\n{total}");
}
