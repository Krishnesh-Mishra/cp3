const LEN: i64 = 200_000;
const PASSES: i64 = 4;
const MOD: i64 = 65521;

fn xs_next(mut x: u64) -> u64 {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    x
}

fn generate() -> Vec<i64> {
    let mut codes: Vec<i64> = Vec::with_capacity(LEN as usize);
    let mut r: u64 = 777777;
    for _i in 0..LEN {
        r = xs_next(r);
        codes.push((r % 256) as i64);
    }
    codes
}

fn upper(c: i64) -> i64 {
    if c >= 97 && c <= 122 {
        c - 32
    } else if c >= 224 && c <= 254 && c != 247 {
        c - 32
    } else if c == 255 {
        255
    } else {
        c
    }
}

fn fold_pass(codes: &[i64], total0: i64) -> i64 {
    let mut total: i64 = total0;
    let mut changed: i64 = 0;
    for i in 0..LEN {
        let c: i64 = codes[i as usize];
        let up: i64 = upper(c);
        if up != c {
            changed += 1;
        }
        total = (total * 31 + up) % MOD;
    }
    total = (total * 31 + changed) % MOD;
    total
}

fn main() {
    let codes = generate();
    let mut total: i64 = 0;
    for _pass in 0..PASSES {
        total = fold_pass(&codes, total);
    }
    println!("{LEN}\n{total}");
}
