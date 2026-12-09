const N: usize = 200_000;
const MOD: i32 = 65521;

fn xs_next(x: u64) -> u64 {
    let mut y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    y
}

fn generate() -> Vec<i32> {
    let mut arr: Vec<i32> = vec![0; N];
    let mut r: u64 = 12345;
    for i in 0..N {
        r = xs_next(r);
        arr[i] = (r % 1_000_000) as i32;
    }
    arr
}

fn sort_range<F: Fn(i32, i32) -> bool>(
    arr: &mut [i32],
    tmp: &mut [i32],
    lo: usize,
    hi: usize,
    cmp: &F,
) {
    if hi - lo <= 1 {
        return;
    }
    let mid = (lo + hi) / 2;
    sort_range(arr, tmp, lo, mid, cmp);
    sort_range(arr, tmp, mid, hi, cmp);
    let mut i = lo;
    let mut j = mid;
    let mut k = lo;
    while i < mid && j < hi {
        if cmp(arr[i], arr[j]) {
            tmp[k] = arr[i];
            i += 1;
        } else {
            tmp[k] = arr[j];
            j += 1;
        }
        k += 1;
    }
    while i < mid {
        tmp[k] = arr[i];
        i += 1;
        k += 1;
    }
    while j < hi {
        tmp[k] = arr[j];
        j += 1;
        k += 1;
    }
    let mut p = lo;
    while p < hi {
        arr[p] = tmp[p];
        p += 1;
    }
}

fn sort_with_comparator<F: Fn(i32, i32) -> bool>(arr: &mut [i32], cmp: &F) {
    let mut tmp: Vec<i32> = vec![0; N];
    sort_range(arr, &mut tmp, 0, N, cmp);
}

fn fold(arr: &[i32], mut total: i32) -> i32 {
    for i in 0..N {
        total = (total * 31 + arr[i]) % MOD;
    }
    total
}

fn main() {
    let mut total: i32 = 0;
    let mut arr = generate();
    sort_with_comparator(&mut arr, &|a: i32, b: i32| a < b);
    total = fold(&arr, total);
    arr = generate();
    sort_with_comparator(&mut arr, &|a: i32, b: i32| a > b);
    total = fold(&arr, total);
    println!("{N}\n{total}");
}
