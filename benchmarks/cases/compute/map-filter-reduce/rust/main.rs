const N: usize = 1_000_000;
const PASSES: usize = 4;
const MOD: i64 = 65521;

fn xs_next(x: u64) -> u64 {
    let mut y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    y
}

fn map_arr<F: Fn(i64) -> i64>(arr: &[i64], f: &F) -> Vec<i64> {
    let mut out: Vec<i64> = Vec::new();
    for i in 0..arr.len() {
        out.push(f(arr[i]));
    }
    out
}

fn filter_arr<F: Fn(i64) -> bool>(arr: &[i64], pred: &F) -> Vec<i64> {
    let mut out: Vec<i64> = Vec::new();
    for i in 0..arr.len() {
        if pred(arr[i]) {
            out.push(arr[i]);
        }
    }
    out
}

fn reduce_arr<F: Fn(i64, i64) -> i64>(arr: &[i64], init: i64, f: &F) -> i64 {
    let mut acc: i64 = init;
    for i in 0..arr.len() {
        acc = f(acc, arr[i]);
    }
    acc
}

fn main() {
    let mut base: Vec<i64> = vec![0; N];
    let mut r: u64 = 12345;
    for i in 0..N {
        r = xs_next(r);
        base[i] = (r % 1000) as i64;
    }

    let mut total: i64 = 0;
    for _pass in 0..PASSES {
        let mapped = map_arr(&base, &|x: i64| x * 3 + 1);
        let filtered = filter_arr(&mapped, &|x: i64| (x % 7) < 3);
        let reduced = reduce_arr(&filtered, 0, &|acc: i64, x: i64| (acc * 31 + x) % MOD);
        total = (total * 31 + reduced) % MOD;
    }
    println!("{N}\n{total}");
}
