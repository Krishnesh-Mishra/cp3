fn apply(input: &[f64], out: &mut [f64], transpose: bool) {
    for (i, value) in out.iter_mut().enumerate() {
        *value = input
            .iter()
            .enumerate()
            .map(|(j, x)| {
                let s = i + j;
                let row = if transpose { j } else { i };
                x / (s * (s + 1) / 2 + row + 1) as f64
            })
            .sum();
    }
}
fn main() {
    let n = std::env::args().nth(1).unwrap().parse().unwrap();
    let mut u = vec![1.; n];
    let mut v = vec![0.; n];
    let mut tmp = vec![0.; n];
    for _ in 0..10 {
        apply(&u, &mut tmp, false);
        apply(&tmp, &mut v, true);
        apply(&v, &mut tmp, false);
        apply(&tmp, &mut u, true);
    }
    let dot = |x: &[f64]| v.iter().zip(x).map(|(a, b)| a * b).sum::<f64>();
    println!("{:.9}", (dot(&u) / dot(&v)).sqrt());
}
