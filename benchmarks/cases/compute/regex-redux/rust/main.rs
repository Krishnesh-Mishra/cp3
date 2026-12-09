const LEN: i64 = 200_000;
const MOD: i64 = 65521;

fn xs_next(mut x: u64) -> u64 {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    x
}

fn main() {
    // Generate LEN codes 0..7 from the xorshift64 stream seeded with
    // 2718: the base code is next % 4 (a, c, g, t), and every 1000th
    // position draws again and overrides with 4 + (next % 4)
    // (b, d, h, v).
    let mut codes: Vec<i64> = vec![0; LEN as usize];
    let mut state: u64 = 2718;
    let mut pos: i64 = 0;
    while pos < LEN {
        state = xs_next(state);
        let mut code: i64 = (state % 4) as i64;
        if pos % 1000 == 999 {
            state = xs_next(state);
            code = 4 + (state % 4) as i64;
        }
        codes[pos as usize] = code;
        pos += 1;
    }

    let mut total: i64 = 0;

    // Phase 1: count each code 0..7 over the text and fold the counts.
    let mut counts: Vec<i64> = vec![0; 8];
    let mut i: i64 = 0;
    while i < LEN {
        let code: i64 = codes[i as usize];
        counts[code as usize] = counts[code as usize] + 1;
        i += 1;
    }
    let mut c: i64 = 0;
    while c < 8 {
        total = (total * 31 + (counts[c as usize] % MOD)) % MOD;
        c += 1;
    }

    // Phase 2: hand-filter, keeping only codes 0..3 and dropping
    // 4..7; fold each kept code in order, then the drop count.
    let mut filtered: Vec<i64> = Vec::new();
    let mut replacements: i64 = 0;
    let mut j: i64 = 0;
    while j < LEN {
        let code: i64 = codes[j as usize];
        if code >= 0 && code <= 3 {
            filtered.push(code);
        } else {
            replacements = replacements + 1;
        }
        j += 1;
    }
    let mut k: usize = 0;
    while k < filtered.len() {
        total = (total * 31 + filtered[k]) % MOD;
        k += 1;
    }
    total = (total * 31 + replacements) % MOD;

    // Phase 3: recount codes 0..3 over the filtered array and fold.
    let mut recount: Vec<i64> = vec![0; 4];
    let mut m: usize = 0;
    while m < filtered.len() {
        let code: i64 = filtered[m];
        recount[code as usize] = recount[code as usize] + 1;
        m += 1;
    }
    let mut r: i64 = 0;
    while r < 4 {
        total = (total * 31 + (recount[r as usize] % MOD)) % MOD;
        r += 1;
    }

    println!("{LEN}\n{total}");
}
