// spectral-norm (rust entry) -- power iteration for the largest singular value.
// Flat Vec<f64> arrays; A(i, j) is evaluated on the fly in the inner loops.

const N: i64 = 400;
const ITERS: i64 = 10;
const MOD: i64 = 65521;

fn a(i: i64, j: i64) -> f64 {
    let den: i64 = (((i + j) * (i + j + 1)) / 2) + i + 1;
    1.0 / (den as f64)
}

fn main() {
    let mut u: Vec<f64> = vec![1.0; N as usize];
    let mut v: Vec<f64> = vec![0.0; N as usize];

    for _it in 0..ITERS {
        for i in 0..N {
            let mut s: f64 = 0.0;
            for j in 0..N {
                s += a(j, i) * u[j as usize];
            }
            v[i as usize] = s;
        }
        for i in 0..N {
            let mut s: f64 = 0.0;
            for j in 0..N {
                s += a(i, j) * v[j as usize];
            }
            u[i as usize] = s;
        }
    }

    let mut ss: f64 = 0.0;
    for i in 0..N {
        ss += u[i as usize] * u[i as usize];
    }
    let norm: f64 = ss.sqrt();

    let mut total: i64 = 0;
    let q: i64 = (norm * 1e12) as i64;
    total = (total * 31 + (q % MOD)) % MOD;
    for i in 0..N {
        let t: i64 = (u[i as usize].abs() * 1e9) as i64 % MOD;
        total = (total * 31 + t) % MOD;
    }

    println!("{N}\n{total}");
}
