import std;

// regex-redux (goose entry) -- deterministic hand-scanned adaptation:
// generate codes, count them, hand-filter the ambiguity codes, and
// recount the filtered codes, all folded into one running total.
// No pattern-matching library is used; every scan is a plain loop
// over the flat i64 code array. Same workload and same output as
// the C++, Rust, Go, Java, JavaScript, Python and cp3 entries.

const LEN: i64 = 200000;
const MOD: i64 = 65521;

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

fn main() {
    // Generate LEN codes 0..7 from the xorshift64 stream seeded with
    // 2718: the base code is next % 4 (a, c, g, t), and every 1000th
    // position draws again and overrides with 4 + (next % 4)
    // (b, d, h, v).
    var codes: i64[>..] = [];
    var state: u64 = 2718;
    for pos in LEN {
        state = xs_next(state);
        var code: i64 = (state % 4) as i64;
        if pos % 1000 == 999 {
            state = xs_next(state);
            code = 4 + ((state % 4) as i64);
        }
        codes.push(code);
    }

    var total: i64 = 0;

    // Phase 1: count each code 0..7 over the text and fold the counts.
    var counts: i64[>..] = [];
    for init in 8 {
        counts.push(0);
    }
    for i in LEN {
        let code: i64 = codes[i];
        counts[code] = counts[code] + 1;
    }
    for c in 8 {
        total = (total * 31 + (counts[c] % MOD)) % MOD;
    }

    // Phase 2: hand-filter, keeping only codes 0..3 and dropping
    // 4..7; fold each kept code in order, then the drop count.
    var filtered: i64[>..] = [];
    var replacements: i64 = 0;
    for j in LEN {
        let code: i64 = codes[j];
        if code >= 0 && code <= 3 {
            filtered.push(code);
        } else {
            replacements = replacements + 1;
        }
    }
    for k in filtered.len {
        total = (total * 31 + filtered[k]) % MOD;
    }
    total = (total * 31 + replacements) % MOD;

    // Phase 3: recount codes 0..3 over the filtered array and fold.
    var recount: i64[>..] = [];
    for init2 in 4 {
        recount.push(0);
    }
    for m in filtered.len {
        let code: i64 = filtered[m];
        recount[code] = recount[code] + 1;
    }
    for r in 4 {
        total = (total * 31 + (recount[r] % MOD)) % MOD;
    }

    print(LEN);
    print(total);
}
