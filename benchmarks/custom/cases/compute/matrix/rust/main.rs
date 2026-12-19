// matrix (rust entry) -- naive i-j-k matrix multiply and transpose.
// Flat Vec<i64> arrays in row-major order (index i * N + j).

const N: i64 = 128;
const NN: i64 = N * N;
const MOD: i64 = 65521;

fn main() {
    let mut a: Vec<i64> = vec![0; NN as usize];
    let mut b: Vec<i64> = vec![0; NN as usize];
    let mut c: Vec<i64> = vec![0; NN as usize];
    let mut ct: Vec<i64> = vec![0; NN as usize];

    for i in 0..N {
        for j in 0..N {
            a[(i * N + j) as usize] = ((i * 31 + j * 7 + 3) % 10007) - 5000;
            b[(i * N + j) as usize] = ((i * 17 + j * 13 + 11) % 10007) - 5000;
        }
    }

    for i in 0..N {
        for j in 0..N {
            for k in 0..N {
                c[(i * N + j) as usize] += a[(i * N + k) as usize] * b[(k * N + j) as usize];
            }
        }
    }

    let mut total: i64 = 0;
    for idx in 0..NN {
        let v: i64 = ((c[idx as usize] % MOD) + MOD) % MOD;
        total = (total * 31 + v) % MOD;
    }

    for i in 0..N {
        for j in 0..N {
            ct[(j * N + i) as usize] = c[(i * N + j) as usize];
        }
    }

    for idx in 0..NN {
        let v: i64 = ((ct[idx as usize] % MOD) + MOD) % MOD;
        total = (total * 31 + v) % MOD;
    }

    println!("{N}\n{total}");
}
