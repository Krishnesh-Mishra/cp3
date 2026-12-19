const WORDS: i64 = 20000;
const MOD: i64 = 65521;

fn xs_next(mut x: u64) -> u64 {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    x
}

// Uniform representation: the text is an i64 code array (one code per
// character), built word by word with a single space code 32 between
// words. No string is ever materialised; split/join/replace/indexOf
// below are hand-written loops over these code arrays.
fn build() -> Vec<i64> {
    let mut r: u64 = 12345;
    let mut text: Vec<i64> = Vec::new();
    for w in 0..WORDS {
        if w > 0 {
            text.push(32);
        }
        r = xs_next(r);
        let len: i64 = 3 + (r % 8) as i64;
        for _j in 0..len {
            r = xs_next(r);
            text.push(97 + (r % 26) as i64);
        }
    }
    text
}

fn main() {
    let text = build();
    let mut total: i64 = 0;

    // split: hand scan on space code 32; parts are the maximal runs
    // between spaces (single spaces, so no empty parts). Record each
    // part's start/length and fold len, first code, last code.
    let mut starts: Vec<i64> = Vec::new();
    let mut lens: Vec<i64> = Vec::new();
    let n = text.len() as i64;
    let mut i: i64 = 0;
    while i < n {
        if text[i as usize] == 32 {
            i += 1;
            continue;
        }
        let start = i;
        while i < n && text[i as usize] != 32 {
            i += 1;
        }
        let len = i - start;
        starts.push(start);
        lens.push(len);
        total = (total * 31 + len) % MOD;
        total = (total * 31 + text[start as usize]) % MOD;
        total = (total * 31 + text[(start + len - 1) as usize]) % MOD;
    }
    let parts = starts.len() as i64;

    // join: hand copy of the parts into a new code array with '-'
    // code 45 between parts; fold the joined length, then every code.
    let mut joined: Vec<i64> = Vec::new();
    for p in 0..parts {
        if p > 0 {
            joined.push(45);
        }
        for k in 0..lens[p as usize] {
            joined.push(text[(starts[p as usize] + k) as usize]);
        }
    }
    total = (total * 31 + joined.len() as i64) % MOD;
    for &c in &joined {
        total = (total * 31 + c) % MOD;
    }

    // indexOf on the ORIGINAL text array: hand search for the pattern
    // codes [116, 104, 101] ("the"), counting overlapping occurrences.
    // Fold the first index (-1 folds as 0), then the count.
    let mut first: i64 = -1;
    let mut count: i64 = 0;
    i = 0;
    while i + 3 <= n {
        if text[i as usize] == 116
            && text[(i + 1) as usize] == 104
            && text[(i + 2) as usize] == 101
        {
            if first == -1 {
                first = i;
            }
            count += 1;
        }
        i += 1;
    }
    total = (total * 31 + if first >= 0 { first } else { 0 }) % MOD;
    total = (total * 31 + count) % MOD;

    // replace: hand rewrite of code 101 ('e') to 69 ('E') in the joined
    // array in place, counting replacements; fold the count, then roll
    // every code of the replaced array into the total.
    let mut repl: i64 = 0;
    for j in 0..joined.len() {
        if joined[j] == 101 {
            joined[j] = 69;
            repl += 1;
        }
    }
    total = (total * 31 + repl) % MOD;
    for &c in &joined {
        total = (total * 31 + c) % MOD;
    }

    println!("{parts}\n{total}");
}
