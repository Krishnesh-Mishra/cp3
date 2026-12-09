const MOD: i64 = 65521;

fn xs_next(x: u64) -> u64 {
    let mut y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    y
}

fn main() {
    let mut total: i64 = 0;

    // Phase A: LCS, 700 x 700 strings, 701 x 701 flat table.
    {
        const WA: usize = 701;
        let mut r: u64 = 555;
        let mut sa: Vec<i64> = vec![0; 700];
        for i in 0..700 {
            r = xs_next(r);
            sa[i] = (r % 20) as i64;
        }
        let mut ta: Vec<i64> = vec![0; 700];
        for i in 0..700 {
            r = xs_next(r);
            ta[i] = (r % 20) as i64;
        }
        let mut dp_a: Vec<i64> = vec![0; WA * WA];
        for i in 1..WA {
            for j in 1..WA {
                if sa[i - 1] == ta[j - 1] {
                    dp_a[i * WA + j] = dp_a[(i - 1) * WA + (j - 1)] + 1;
                } else {
                    let mut best: i64 = dp_a[(i - 1) * WA + j];
                    let left: i64 = dp_a[i * WA + (j - 1)];
                    if left > best { best = left; }
                    dp_a[i * WA + j] = best;
                }
            }
        }
        total = (total * 31 + dp_a[700 * WA + 700]) % MOD;
    }

    // Phase B: edit distance, 400 x 400 strings, 401 x 401 flat table.
    {
        const WB: usize = 401;
        let mut r: u64 = 555;
        let mut ea: Vec<i64> = vec![0; 400];
        for i in 0..400 {
            r = xs_next(r);
            ea[i] = (r % 26) as i64;
        }
        let mut eb: Vec<i64> = vec![0; 400];
        for i in 0..400 {
            r = xs_next(r);
            eb[i] = (r % 26) as i64;
        }
        let mut dp_b: Vec<i64> = vec![0; WB * WB];
        for i in 0..WB { dp_b[i * WB + 0] = i as i64; }
        for j in 0..WB { dp_b[0 * WB + j] = j as i64; }
        for i in 1..WB {
            for j in 1..WB {
                let mut cost: i64 = 1;
                if ea[i - 1] == eb[j - 1] { cost = 0; }
                let mut best: i64 = dp_b[(i - 1) * WB + j] + 1;
                let ins: i64 = dp_b[i * WB + (j - 1)] + 1;
                if ins < best { best = ins; }
                let sub: i64 = dp_b[(i - 1) * WB + (j - 1)] + cost;
                if sub < best { best = sub; }
                dp_b[i * WB + j] = best;
            }
        }
        total = (total * 31 + dp_b[400 * WB + 400]) % MOD;
    }

    // Phase C: knapsack, 300 items, capacity 3000, 301 x 3001 flat table.
    {
        const WC: usize = 3001;
        let mut r: u64 = 555;
        let mut weights: Vec<i64> = vec![0; 300];
        let mut values: Vec<i64> = vec![0; 300];
        for i in 0..300 {
            r = xs_next(r);
            weights[i] = 1 + ((r % 50) as i64);
            r = xs_next(r);
            values[i] = 1 + ((r % 100) as i64);
        }
        let mut dp_c: Vec<i64> = vec![0; 301 * WC];
        for i in 1..301 {
            let wi: i64 = weights[i - 1];
            let vi: i64 = values[i - 1];
            let wi_usize: usize = wi as usize;
            for cap in 0..WC {
                if wi_usize <= cap {
                    let mut best: i64 = dp_c[(i - 1) * WC + cap];
                    let take: i64 = dp_c[(i - 1) * WC + (cap - wi_usize)] + vi;
                    if take > best { best = take; }
                    dp_c[i * WC + cap] = best;
                } else {
                    dp_c[i * WC + cap] = dp_c[(i - 1) * WC + cap];
                }
            }
        }
        total = (total * 31 + dp_c[300 * WC + 3000]) % MOD;
    }

    // Phase D: Floyd-Warshall, N = 110, flat N x N table.
    {
        const N: usize = 110;
        const INF: i64 = 1000000000;
        let mut r: u64 = 555;
        let mut dist: Vec<i64> = vec![INF; N * N];
        for i in 0..N { dist[i * N + i] = 0; }
        for i in 0..N {
            let targets: [usize; 3] = [(i + 1) % N, (i * 7 + 3) % N, (i * 13 + 29) % N];
            for &j in targets.iter() {
                if j != i {
                    r = xs_next(r);
                    let w: i64 = 1 + ((r % 97) as i64);
                    if w < dist[i * N + j] { dist[i * N + j] = w; }
                }
            }
        }
        for k in 0..N {
            for i in 0..N {
                for j in 0..N {
                    let cand: i64 = dist[i * N + k] + dist[k * N + j];
                    if cand < dist[i * N + j] { dist[i * N + j] = cand; }
                }
            }
        }
        for i in 0..N {
            total = (total * 31 + (dist[i] % MOD)) % MOD;
        }
    }

    println!("4\n{total}");
}
