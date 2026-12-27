use num_bigint::BigInt;
fn main() {
    let n: usize = std::env::args().nth(1).unwrap().parse().unwrap();
    let (mut q, mut r, mut t) = (BigInt::from(1), BigInt::from(0), BigInt::from(1));
    let (mut k, mut printed) = (1u64, 0);
    let mut line = String::new();
    while printed < n {
        let digit = (&q * 3u32 + &r) / &t;
        if digit == (&q * 4u32 + &r) / &t {
            r = (&r - &t * &digit) * 10u32;
            q *= 10u32;
            line.push_str(&digit.to_string());
            printed += 1;
            if printed % 10 == 0 || printed == n {
                println!("{line:<10}\t:{printed}");
                line.clear();
            }
        } else {
            let odd = 2 * k + 1;
            r = (&r + &q * 2u32) * odd;
            t *= odd;
            q *= k;
            k += 1;
        }
    }
}
