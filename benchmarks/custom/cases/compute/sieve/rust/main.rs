const N: i64 = 5_000_000;
const MOD: i64 = 65521;

fn main() {
    let mut is_composite = vec![0i64; (N + 1) as usize];
    is_composite[0] = 1;
    is_composite[1] = 1;
    // Odd-only marking below never touches even numbers, so every even
    // number from 4 up is composite and is marked up front.
    let mut even: i64 = 4;
    while even <= N {
        is_composite[even as usize] = 1;
        even += 2;
    }
    let mut i: i64 = 3;
    while i * i <= N {
        if is_composite[i as usize] == 0 {
            let mut j: i64 = i * i;
            while j <= N {
                is_composite[j as usize] = 1;
                j += 2 * i;
            }
        }
        i += 2;
    }
    let mut pi: i64 = 0;
    let mut k: i64 = 2;
    while k <= N {
        if is_composite[k as usize] == 0 {
            pi += 1;
        }
        k += 1;
    }
    let mut total: i64 = 0;
    let mut m: i64 = 2;
    while m <= N {
        if is_composite[m as usize] == 0 {
            total = (total * 31 + (m % MOD)) % MOD;
        }
        m += 1;
    }
    println!("{pi}\n{total}");
}
