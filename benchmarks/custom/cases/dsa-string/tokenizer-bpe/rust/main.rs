const TEXT_BYTES: i64 = 300000;
const MERGES: i64 = 64;
const MOD: i64 = 1000003;

const WORDS: [&str; 64] = [
    "time", "year", "work", "home", "over", "under", "river", "stone",
    "forest", "mountain", "garden", "silver", "golden", "winter",
    "summer", "spring", "autumn", "morning", "evening", "window",
    "village", "planet", "harbor", "meadow", "breeze", "cloud", "storm",
    "thunder", "lightning", "rainbow", "sunshine", "moonlight",
    "starlight", "firefly", "butterfly", "dragonfly", "ladybug",
    "grasshopper", "caterpillar", "honeybee", "dragon", "phoenix",
    "unicorn", "griffin", "wizard", "knight", "warrior", "healer",
    "archer", "rogue", "bard", "monk", "priest", "temple", "castle",
    "tower", "bridge", "tunnel", "canyon", "valley", "desert", "oasis",
    "island", "lagoon",
];

fn lcg_next(state: u32) -> u32 {
    state.wrapping_mul(1664525).wrapping_add(1013904223)
}

fn main() {
    // Text: LCG32 seed 4242; append WORDS[next() % 64] + " " until the
    // byte length reaches TEXT_BYTES (the final word may overshoot).
    let mut state: u32 = 4242;
    let mut text: Vec<i64> = Vec::with_capacity((TEXT_BYTES + 16) as usize);
    while (text.len() as i64) < TEXT_BYTES {
        state = lcg_next(state);
        let word = WORDS[(state % 64) as usize];
        for &byte in word.as_bytes() {
            text.push(byte as i64);
        }
        text.push(32);
    }

    // Fixed merge table: LCG32 seed 777 picks a word, then a position
    // inside it; the pair is the two bytes at that position. Rank r
    // creates token id 256 + r. (See README for why this differs from
    // the naive next() % (256 + r) draw.)
    state = 777;
    let mut pair_a: Vec<i64> = Vec::with_capacity(MERGES as usize);
    let mut pair_b: Vec<i64> = Vec::with_capacity(MERGES as usize);
    for _r in 0..MERGES {
        state = lcg_next(state);
        let word = WORDS[(state % 64) as usize].as_bytes();
        state = lcg_next(state);
        let pos = (state as usize) % (word.len() - 1);
        pair_a.push(word[pos] as i64);
        pair_b.push(word[pos + 1] as i64);
    }

    // Encode: token ids start as the text bytes; one left-to-right pass
    // per rank merges every non-overlapping occurrence of the pair.
    let mut toks: Vec<i64> = text.clone();
    let mut merged_total: i64 = 0;
    for r in 0..MERGES {
        let a = pair_a[r as usize];
        let b = pair_b[r as usize];
        let new_id = 256 + r;
        let mut out: Vec<i64> = Vec::with_capacity(toks.len());
        let n = toks.len() as i64;
        let mut i: i64 = 0;
        while i < n {
            if i + 1 < n
                && toks[i as usize] == a
                && toks[(i + 1) as usize] == b
            {
                out.push(new_id);
                i += 2;
                merged_total += 1;
            } else {
                out.push(toks[i as usize]);
                i += 1;
            }
        }
        toks = out;
    }

    // Fold the encoded ids.
    let mut h: i64 = 0;
    for &tok in &toks {
        h = (h * 31 + tok) % MOD;
    }

    // Decode by iterative expansion over an explicit stack, then fold
    // both byte sequences and compare them (and the bytes themselves).
    let mut decoded: Vec<i64> = Vec::with_capacity(text.len());
    let mut stack: Vec<i64> = vec![0; 2 * toks.len() + 64];
    let mut sp: usize = 0;
    for &tok in &toks {
        stack[sp] = tok;
        sp += 1;
        while sp > 0 {
            sp -= 1;
            let x = stack[sp];
            if x < 256 {
                decoded.push(x);
            } else {
                stack[sp] = pair_b[(x - 256) as usize];
                sp += 1;
                stack[sp] = pair_a[(x - 256) as usize];
                sp += 1;
            }
        }
    }

    let mut decoded_match: i64 = 1;
    let mut h_text: i64 = 0;
    let mut h_decoded: i64 = 0;
    if decoded.len() != text.len() {
        decoded_match = 0;
    } else {
        for i in 0..text.len() {
            h_text = (h_text * 31 + text[i]) % MOD;
            h_decoded = (h_decoded * 31 + decoded[i]) % MOD;
            if text[i] != decoded[i] {
                decoded_match = 0;
            }
        }
        if h_text != h_decoded {
            decoded_match = 0;
        }
    }

    println!("{}\n{}\n{}\n{}", toks.len(), h, merged_total, decoded_match);
}
