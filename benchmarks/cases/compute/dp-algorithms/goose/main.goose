import std;

const MOD: i64 = 65521;

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

fn main() {
    var total: i64 = 0;

    // Phase A: LCS, 700 x 700 strings, 701 x 701 flat table.
    {
        let WA: i64 = 701;
        var r: u64 = 555;
        var sa: i64[>..] = [];
        var i: i64 = 0;
        while i < 700 {
            r = xs_next(r);
            sa.push((r % 20) as i64);
            i += 1;
        }
        var ta: i64[>..] = [];
        i = 0;
        while i < 700 {
            r = xs_next(r);
            ta.push((r % 20) as i64);
            i += 1;
        }
        var dpA: i64[>..] = [];
        var z: i64 = 0;
        while z < WA * WA {
            dpA.push(0);
            z += 1;
        }
        i = 1;
        while i < WA {
            var j: i64 = 1;
            while j < WA {
                if sa[i - 1] == ta[j - 1] {
                    dpA[i * WA + j] = dpA[(i - 1) * WA + (j - 1)] + 1;
                } else {
                    var best: i64 = dpA[(i - 1) * WA + j];
                    let left: i64 = dpA[i * WA + (j - 1)];
                    if left > best { best = left; }
                    dpA[i * WA + j] = best;
                }
                j += 1;
            }
            i += 1;
        }
        total = (total * 31 + dpA[700 * WA + 700]) % MOD;
    }

    // Phase B: edit distance, 400 x 400 strings, 401 x 401 flat table.
    {
        let WB: i64 = 401;
        var r: u64 = 555;
        var ea: i64[>..] = [];
        var i: i64 = 0;
        while i < 400 {
            r = xs_next(r);
            ea.push((r % 26) as i64);
            i += 1;
        }
        var eb: i64[>..] = [];
        i = 0;
        while i < 400 {
            r = xs_next(r);
            eb.push((r % 26) as i64);
            i += 1;
        }
        var dpB: i64[>..] = [];
        var z: i64 = 0;
        while z < WB * WB {
            dpB.push(0);
            z += 1;
        }
        i = 0;
        while i < WB {
            dpB[i * WB + 0] = i;
            i += 1;
        }
        var j: i64 = 0;
        while j < WB {
            dpB[0 * WB + j] = j;
            j += 1;
        }
        i = 1;
        while i < WB {
            j = 1;
            while j < WB {
                var cost: i64 = 1;
                if ea[i - 1] == eb[j - 1] { cost = 0; }
                var best: i64 = dpB[(i - 1) * WB + j] + 1;
                let ins: i64 = dpB[i * WB + (j - 1)] + 1;
                if ins < best { best = ins; }
                let sub: i64 = dpB[(i - 1) * WB + (j - 1)] + cost;
                if sub < best { best = sub; }
                dpB[i * WB + j] = best;
                j += 1;
            }
            i += 1;
        }
        total = (total * 31 + dpB[400 * WB + 400]) % MOD;
    }

    // Phase C: knapsack, 300 items, capacity 3000, 301 x 3001 flat table.
    {
        let WC: i64 = 3001;
        var r: u64 = 555;
        var weights: i64[>..] = [];
        var values: i64[>..] = [];
        var i: i64 = 0;
        while i < 300 {
            r = xs_next(r);
            weights.push(1 + ((r % 50) as i64));
            r = xs_next(r);
            values.push(1 + ((r % 100) as i64));
            i += 1;
        }
        var dpC: i64[>..] = [];
        var z: i64 = 0;
        while z < 301 * WC {
            dpC.push(0);
            z += 1;
        }
        i = 1;
        while i < 301 {
            let wi: i64 = weights[i - 1];
            let vi: i64 = values[i - 1];
            var cap: i64 = 0;
            while cap < WC {
                if wi <= cap {
                    var best: i64 = dpC[(i - 1) * WC + cap];
                    let take: i64 = dpC[(i - 1) * WC + (cap - wi)] + vi;
                    if take > best { best = take; }
                    dpC[i * WC + cap] = best;
                } else {
                    dpC[i * WC + cap] = dpC[(i - 1) * WC + cap];
                }
                cap += 1;
            }
            i += 1;
        }
        total = (total * 31 + dpC[300 * WC + 3000]) % MOD;
    }

    // Phase D: Floyd-Warshall, N = 110, flat N x N table.
    // Targets are unrolled in the listed order (goose house style).
    {
        let N: i64 = 110;
        let INF: i64 = 1000000000;
        var r: u64 = 555;
        var dist: i64[>..] = [];
        var z: i64 = 0;
        while z < N * N {
            dist.push(INF);
            z += 1;
        }
        var i: i64 = 0;
        while i < N {
            dist[i * N + i] = 0;
            i += 1;
        }
        i = 0;
        while i < N {
            let j0: i64 = (i + 1) % N;
            if j0 != i {
                r = xs_next(r);
                let w0: i64 = 1 + ((r % 97) as i64);
                if w0 < dist[i * N + j0] { dist[i * N + j0] = w0; }
            }
            let j1: i64 = (i * 7 + 3) % N;
            if j1 != i {
                r = xs_next(r);
                let w1: i64 = 1 + ((r % 97) as i64);
                if w1 < dist[i * N + j1] { dist[i * N + j1] = w1; }
            }
            let j2: i64 = (i * 13 + 29) % N;
            if j2 != i {
                r = xs_next(r);
                let w2: i64 = 1 + ((r % 97) as i64);
                if w2 < dist[i * N + j2] { dist[i * N + j2] = w2; }
            }
            i += 1;
        }
        var k: i64 = 0;
        while k < N {
            i = 0;
            while i < N {
                var j: i64 = 0;
                while j < N {
                    let cand: i64 = dist[i * N + k] + dist[k * N + j];
                    if cand < dist[i * N + j] { dist[i * N + j] = cand; }
                    j += 1;
                }
                i += 1;
            }
            k += 1;
        }
        i = 0;
        while i < N {
            total = (total * 31 + (dist[i] % MOD)) % MOD;
            i += 1;
        }
    }

    print(4);
    print(total);
}
