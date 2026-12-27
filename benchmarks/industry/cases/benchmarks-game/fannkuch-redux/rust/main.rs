fn main() {
    let n: usize = std::env::args().nth(1).unwrap().parse().unwrap();
    let mut perm: Vec<_> = (1..=n).collect();
    let mut remaining: Vec<_> = (0..=n).collect();
    let mut scratch = perm.clone();
    let (mut checksum, mut maximum, mut sign) = (0i64, 0, 1);
    loop {
        scratch.copy_from_slice(&perm);
        let mut flips = 0;
        while scratch[0] != 1 {
            let width = scratch[0];
            scratch[..width].reverse();
            flips += 1;
        }
        maximum = maximum.max(flips);
        checksum += sign * flips;
        sign = -sign;
        let mut width = 2;
        while width <= n {
            perm[..width].rotate_left(1);
            remaining[width] -= 1;
            if remaining[width] > 0 {
                break;
            }
            remaining[width] = width;
            width += 1;
        }
        if width > n {
            break;
        }
    }
    println!("{checksum}\nPfannkuchen({n}) = {maximum}");
}
