const LEN: i64 = 500_000;
const PATLEN: i64 = 16;
const MOD: i64 = 65521;

fn xs_next(x: u64) -> u64 {
    let mut y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    y
}

fn main() {
    let mut r: u64 = 86420;
    let mut text: Vec<i64> = Vec::with_capacity(LEN as usize);
    for _i in 0..LEN {
        r = xs_next(r);
        text.push((r % 4) as i64);
    }

    let mut pattern: Vec<i64> = Vec::with_capacity(PATLEN as usize);
    for _p in 0..PATLEN {
        r = xs_next(r);
        pattern.push((r % 4) as i64);
    }

    let plants: [i64; 4] = [1000, 100000, 250000, 499000];
    for plant in 0..4 {
        let pos = plants[plant as usize];
        for k in 0..PATLEN {
            text[(pos + k) as usize] = pattern[k as usize];
        }
    }

    let mut pi: Vec<i64> = vec![0; PATLEN as usize];
    let mut pk: i64 = 0;
    for i in 1..PATLEN {
        while pk > 0 && pattern[pk as usize] != pattern[i as usize] {
            pk = pi[(pk - 1) as usize];
        }
        if pattern[pk as usize] == pattern[i as usize] {
            pk += 1;
        }
        pi[i as usize] = pk;
    }

    let mut total: i64 = 0;
    for f in 0..PATLEN {
        total = (total * 31 + pi[f as usize]) % MOD;
    }

    let mut count: i64 = 0;
    let mut j: i64 = 0;
    for i in 0..LEN {
        while j > 0 && text[i as usize] != pattern[j as usize] {
            j = pi[(j - 1) as usize];
        }
        if text[i as usize] == pattern[j as usize] {
            j += 1;
        }
        if j == PATLEN {
            count += 1;
            total = (total * 31 + ((i - PATLEN + 1) % MOD)) % MOD;
            j = pi[(j - 1) as usize];
        }
    }
    total = (total * 31 + count) % MOD;

    println!("{count}\n{total}");
}
