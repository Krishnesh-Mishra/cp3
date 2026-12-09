const N: i64 = 11;
const MOD: i64 = 65521;

fn main() {
    let mut perm = vec![0i64; N as usize];
    for i in 0..N {
        perm[i as usize] = i + 1;
    }
    let mut temp = vec![0i64; N as usize];
    let mut count = vec![0i64; (N + 1) as usize];
    for m in 1..=N {
        count[m as usize] = m;
    }
    let mut fact: i64 = 1;
    for i in 2..=N {
        fact *= i;
    }
    let mut max_flips: i64 = 0;
    let mut total: i64 = 0;
    for p in 0..fact {
        for i in 0..N {
            temp[i as usize] = perm[i as usize];
        }
        let mut flips: i64 = 0;
        while temp[0] != 1 {
            let k = temp[0];
            let mut lo: i64 = 0;
            let mut hi: i64 = k - 1;
            while lo < hi {
                let t = temp[lo as usize];
                temp[lo as usize] = temp[hi as usize];
                temp[hi as usize] = t;
                lo += 1;
                hi -= 1;
            }
            flips += 1;
        }
        if flips > max_flips {
            max_flips = flips;
        }
        if p % 2 == 0 {
            total = (total * 31 + flips) % MOD;
        } else {
            total = ((total * 31 - flips) % MOD + MOD) % MOD;
        }
        if p + 1 < fact {
            let mut m: i64 = 2;
            while m <= N {
                let first = perm[0];
                for j in 0..m - 1 {
                    perm[j as usize] = perm[(j + 1) as usize];
                }
                perm[(m - 1) as usize] = first;
                if count[m as usize] > 1 {
                    count[m as usize] -= 1;
                    break;
                }
                count[m as usize] = m;
                m += 1;
            }
        }
    }
    println!("{max_flips}\n{total}");
}
