const INT_N: usize = 1_000_000;
const STRING_N: usize = 100_000;
const OBJECT_N: usize = 200_000;
const STRING_LEN: usize = 8;
const MOD: i64 = 65521;

#[derive(Clone, Copy)]
struct Item {
    key: i64,
    tag: i64,
}

fn xs_next(x: u64) -> u64 {
    let mut y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    y
}

fn compare_str(a: &str, b: &str) -> i32 {
    let ab = a.as_bytes();
    let bb = b.as_bytes();
    let mut n = ab.len();
    if bb.len() < n {
        n = bb.len();
    }
    let mut i = 0;
    while i < n {
        let ca = ab[i];
        let cb = bb[i];
        if ca != cb {
            if ca < cb {
                return -1;
            }
            return 1;
        }
        i += 1;
    }
    if ab.len() < bb.len() {
        return -1;
    }
    if ab.len() > bb.len() {
        return 1;
    }
    0
}

fn sort_ints(a: &mut [i32], aux: &mut [i32]) {
    let n = a.len();
    let mut width = 1;
    while width < n {
        let mut lo = 0;
        while lo < n {
            let mut mid = lo + width;
            if mid > n {
                mid = n;
            }
            let mut hi = lo + 2 * width;
            if hi > n {
                hi = n;
            }
            if mid < hi {
                let (mut i, mut j, mut k) = (lo, mid, lo);
                while i < mid && j < hi {
                    if a[i] <= a[j] {
                        aux[k] = a[i];
                        i += 1;
                    } else {
                        aux[k] = a[j];
                        j += 1;
                    }
                    k += 1;
                }
                while i < mid {
                    aux[k] = a[i];
                    i += 1;
                    k += 1;
                }
                while j < hi {
                    aux[k] = a[j];
                    j += 1;
                    k += 1;
                }
                let mut p = lo;
                while p < hi {
                    a[p] = aux[p];
                    p += 1;
                }
            }
            lo += 2 * width;
        }
        width *= 2;
    }
}

fn sort_strings(a: &mut [String], aux: &mut [String]) {
    let n = a.len();
    let mut width = 1;
    while width < n {
        let mut lo = 0;
        while lo < n {
            let mut mid = lo + width;
            if mid > n {
                mid = n;
            }
            let mut hi = lo + 2 * width;
            if hi > n {
                hi = n;
            }
            if mid < hi {
                let (mut i, mut j, mut k) = (lo, mid, lo);
                while i < mid && j < hi {
                    if compare_str(&a[i], &a[j]) <= 0 {
                        aux[k] = a[i].clone();
                        i += 1;
                    } else {
                        aux[k] = a[j].clone();
                        j += 1;
                    }
                    k += 1;
                }
                while i < mid {
                    aux[k] = a[i].clone();
                    i += 1;
                    k += 1;
                }
                while j < hi {
                    aux[k] = a[j].clone();
                    j += 1;
                    k += 1;
                }
                let mut p = lo;
                while p < hi {
                    a[p] = aux[p].clone();
                    p += 1;
                }
            }
            lo += 2 * width;
        }
        width *= 2;
    }
}

fn sort_items(a: &mut [Item], aux: &mut [Item]) {
    let n = a.len();
    let mut width = 1;
    while width < n {
        let mut lo = 0;
        while lo < n {
            let mut mid = lo + width;
            if mid > n {
                mid = n;
            }
            let mut hi = lo + 2 * width;
            if hi > n {
                hi = n;
            }
            if mid < hi {
                let (mut i, mut j, mut k) = (lo, mid, lo);
                while i < mid && j < hi {
                    if a[i].key <= a[j].key {
                        aux[k] = a[i];
                        i += 1;
                    } else {
                        aux[k] = a[j];
                        j += 1;
                    }
                    k += 1;
                }
                while i < mid {
                    aux[k] = a[i];
                    i += 1;
                    k += 1;
                }
                while j < hi {
                    aux[k] = a[j];
                    j += 1;
                    k += 1;
                }
                let mut p = lo;
                while p < hi {
                    a[p] = aux[p];
                    p += 1;
                }
            }
            lo += 2 * width;
        }
        width *= 2;
    }
}

fn main() {
    let mut r: u64 = 12345;
    let mut total: i64 = 0;

    let mut ints: Vec<i32> = vec![0; INT_N];
    let mut i = 0;
    while i < INT_N {
        r = xs_next(r);
        ints[i] = (r % 1_000_000) as i32;
        i += 1;
    }
    sort_ints(&mut ints, &mut vec![0; INT_N]);
    for v in &ints {
        total = (total * 31 + (*v as i64 % MOD)) % MOD;
    }

    let mut strings: Vec<String> = vec![String::new(); STRING_N];
    let mut i = 0;
    while i < STRING_N {
        let mut s = String::with_capacity(STRING_LEN);
        let mut j = 0;
        while j < STRING_LEN {
            r = xs_next(r);
            s.push((b'a' + (r % 26) as u8) as char);
            j += 1;
        }
        strings[i] = s;
        i += 1;
    }
    sort_strings(&mut strings, &mut vec![String::new(); STRING_N]);
    for s in &strings {
        let bytes = s.as_bytes();
        let mut j = 0;
        while j < bytes.len() {
            total = (total * 31 + bytes[j] as i64) % MOD;
            j += 1;
        }
    }

    let mut items: Vec<Item> = Vec::with_capacity(OBJECT_N);
    let mut i = 0;
    while i < OBJECT_N {
        r = xs_next(r);
        items.push(Item {
            key: (r % 100_000) as i64,
            tag: i as i64,
        });
        i += 1;
    }
    sort_items(
        &mut items,
        &mut vec![
            Item {
                key: 0,
                tag: 0
            };
            OBJECT_N
        ],
    );
    for item in &items {
        total = (total * 31 + (item.tag % MOD)) % MOD;
    }

    println!("{INT_N}\n{total}");
}
