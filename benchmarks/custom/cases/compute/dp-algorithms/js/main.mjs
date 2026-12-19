const MOD = 65521;
const MASK = 0xFFFFFFFFFFFFFFFFn;

function xs_next(x) {
    let y = x;
    y ^= (y << 13n) & MASK;
    y ^= y >> 7n;
    y ^= (y << 17n) & MASK;
    return y & MASK;
}

let total = 0;

// Phase A: LCS, 700 x 700 strings, 701 x 701 flat table.
{
    const WA = 701;
    let r = 555n;
    const sa = new Array(700);
    for (let i = 0; i < 700; ++i) {
        r = xs_next(r);
        sa[i] = Number(r % 20n);
    }
    const ta = new Array(700);
    for (let i = 0; i < 700; ++i) {
        r = xs_next(r);
        ta[i] = Number(r % 20n);
    }
    const dpA = new Array(WA * WA).fill(0);
    for (let i = 1; i < WA; ++i) {
        for (let j = 1; j < WA; ++j) {
            if (sa[i - 1] === ta[j - 1]) {
                dpA[i * WA + j] = dpA[(i - 1) * WA + (j - 1)] + 1;
            } else {
                let best = dpA[(i - 1) * WA + j];
                const left = dpA[i * WA + (j - 1)];
                if (left > best) { best = left; }
                dpA[i * WA + j] = best;
            }
        }
    }
    total = (total * 31 + dpA[700 * WA + 700]) % MOD;
}

// Phase B: edit distance, 400 x 400 strings, 401 x 401 flat table.
{
    const WB = 401;
    let r = 555n;
    const ea = new Array(400);
    for (let i = 0; i < 400; ++i) {
        r = xs_next(r);
        ea[i] = Number(r % 26n);
    }
    const eb = new Array(400);
    for (let i = 0; i < 400; ++i) {
        r = xs_next(r);
        eb[i] = Number(r % 26n);
    }
    const dpB = new Array(WB * WB).fill(0);
    for (let i = 0; i < WB; ++i) { dpB[i * WB + 0] = i; }
    for (let j = 0; j < WB; ++j) { dpB[0 * WB + j] = j; }
    for (let i = 1; i < WB; ++i) {
        for (let j = 1; j < WB; ++j) {
            let cost = 1;
            if (ea[i - 1] === eb[j - 1]) { cost = 0; }
            let best = dpB[(i - 1) * WB + j] + 1;
            const ins = dpB[i * WB + (j - 1)] + 1;
            if (ins < best) { best = ins; }
            const sub = dpB[(i - 1) * WB + (j - 1)] + cost;
            if (sub < best) { best = sub; }
            dpB[i * WB + j] = best;
        }
    }
    total = (total * 31 + dpB[400 * WB + 400]) % MOD;
}

// Phase C: knapsack, 300 items, capacity 3000, 301 x 3001 flat table.
{
    const WC = 3001;
    let r = 555n;
    const weights = new Array(300);
    const values = new Array(300);
    for (let i = 0; i < 300; ++i) {
        r = xs_next(r);
        weights[i] = 1 + Number(r % 50n);
        r = xs_next(r);
        values[i] = 1 + Number(r % 100n);
    }
    const dpC = new Array(301 * WC).fill(0);
    for (let i = 1; i < 301; ++i) {
        const wi = weights[i - 1];
        const vi = values[i - 1];
        for (let cap = 0; cap < WC; ++cap) {
            if (wi <= cap) {
                let best = dpC[(i - 1) * WC + cap];
                const take = dpC[(i - 1) * WC + (cap - wi)] + vi;
                if (take > best) { best = take; }
                dpC[i * WC + cap] = best;
            } else {
                dpC[i * WC + cap] = dpC[(i - 1) * WC + cap];
            }
        }
    }
    total = (total * 31 + dpC[300 * WC + 3000]) % MOD;
}

// Phase D: Floyd-Warshall, N = 110, flat N x N table.
{
    const N = 110;
    const INF = 1000000000;
    let r = 555n;
    const dist = new Array(N * N).fill(INF);
    for (let i = 0; i < N; ++i) { dist[i * N + i] = 0; }
    for (let i = 0; i < N; ++i) {
        const targets = [(i + 1) % N, (i * 7 + 3) % N, (i * 13 + 29) % N];
        for (let t = 0; t < targets.length; ++t) {
            const j = targets[t];
            if (j !== i) {
                r = xs_next(r);
                const w = 1 + Number(r % 97n);
                if (w < dist[i * N + j]) { dist[i * N + j] = w; }
            }
        }
    }
    for (let k = 0; k < N; ++k) {
        for (let i = 0; i < N; ++i) {
            for (let j = 0; j < N; ++j) {
                const cand = dist[i * N + k] + dist[k * N + j];
                if (cand < dist[i * N + j]) { dist[i * N + j] = cand; }
            }
        }
    }
    for (let i = 0; i < N; ++i) {
        total = (total * 31 + (dist[i] % MOD)) % MOD;
    }
}

console.log(4);
console.log(total);
