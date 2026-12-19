import std;
import math;

// spectral-norm (goose entry) -- power iteration for the largest singular value.
// Flat f64[>..] arrays; A(i, j) is evaluated on the fly in the inner loops.

fn A(i: i64, j: i64) -> f64 {
    let den: i64 = (((i + j) * (i + j + 1)) / 2) + i + 1;
    return 1.0 / (den as f64);
}

fn main() {
    var u: f64[>..] = [];
    var v: f64[>..] = [];

    for idx in 400 {
        u.push(1.0);
        v.push(0.0);
    }

    for it in 10 {
        for i in 400 {
            var s: f64 = 0.0;
            for j in 400 {
                s = s + A(j, i) * u[j];
            }
            v[i] = s;
        }
        for i in 400 {
            var s: f64 = 0.0;
            for j in 400 {
                s = s + A(i, j) * v[j];
            }
            u[i] = s;
        }
    }

    var ss: f64 = 0.0;
    for i in 400 {
        ss = ss + u[i] * u[i];
    }
    let norm: f64 = sqrt(ss);

    var total: i64 = 0;
    let q: i64 = (norm * 1000000000000.0) as i64;
    total = (total * 31 + (q % 65521)) % 65521;
    for i in 400 {
        let t: i64 = ((abs(u[i]) * 1000000000.0) as i64) % 65521;
        total = (total * 31 + t) % 65521;
    }

    print(400);
    print(total);
}
