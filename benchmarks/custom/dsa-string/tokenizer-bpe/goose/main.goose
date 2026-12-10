import std;

// tokenizer-bpe (goose entry) -- same workload and output as every other
// entry. Following the goose string precedents, no string type is used:
// WORDS is a flat i64 code array (one code per letter, 0 between words;
// the comment on each line spells the word the codes belong to), split
// into per-word starts/lengths by a hand scan for code 0.

const TEXT_BYTES: i64 = 300000;
const MERGES: i64 = 64;
const MOD: i64 = 1000003;
const MASK32: u64 = 4294967295;

fn lcg_next(state: u64) -> u64 {
    var y = state * 1664525;
    y = y + 1013904223;
    y = y & MASK32;
    return y;
}

fn main() {
    var word_codes: i64[>..] = [];
    word_codes.push(116); word_codes.push(105); word_codes.push(109); word_codes.push(101); // "time"
    word_codes.push(0);
    word_codes.push(121); word_codes.push(101); word_codes.push(97); word_codes.push(114); // "year"
    word_codes.push(0);
    word_codes.push(119); word_codes.push(111); word_codes.push(114); word_codes.push(107); // "work"
    word_codes.push(0);
    word_codes.push(104); word_codes.push(111); word_codes.push(109); word_codes.push(101); // "home"
    word_codes.push(0);
    word_codes.push(111); word_codes.push(118); word_codes.push(101); word_codes.push(114); // "over"
    word_codes.push(0);
    word_codes.push(117); word_codes.push(110); word_codes.push(100); word_codes.push(101); word_codes.push(114); // "under"
    word_codes.push(0);
    word_codes.push(114); word_codes.push(105); word_codes.push(118); word_codes.push(101); word_codes.push(114); // "river"
    word_codes.push(0);
    word_codes.push(115); word_codes.push(116); word_codes.push(111); word_codes.push(110); word_codes.push(101); // "stone"
    word_codes.push(0);
    word_codes.push(102); word_codes.push(111); word_codes.push(114); word_codes.push(101); word_codes.push(115); word_codes.push(116); // "forest"
    word_codes.push(0);
    word_codes.push(109); word_codes.push(111); word_codes.push(117); word_codes.push(110); word_codes.push(116); word_codes.push(97); word_codes.push(105); word_codes.push(110); // "mountain"
    word_codes.push(0);
    word_codes.push(103); word_codes.push(97); word_codes.push(114); word_codes.push(100); word_codes.push(101); word_codes.push(110); // "garden"
    word_codes.push(0);
    word_codes.push(115); word_codes.push(105); word_codes.push(108); word_codes.push(118); word_codes.push(101); word_codes.push(114); // "silver"
    word_codes.push(0);
    word_codes.push(103); word_codes.push(111); word_codes.push(108); word_codes.push(100); word_codes.push(101); word_codes.push(110); // "golden"
    word_codes.push(0);
    word_codes.push(119); word_codes.push(105); word_codes.push(110); word_codes.push(116); word_codes.push(101); word_codes.push(114); // "winter"
    word_codes.push(0);
    word_codes.push(115); word_codes.push(117); word_codes.push(109); word_codes.push(109); word_codes.push(101); word_codes.push(114); // "summer"
    word_codes.push(0);
    word_codes.push(115); word_codes.push(112); word_codes.push(114); word_codes.push(105); word_codes.push(110); word_codes.push(103); // "spring"
    word_codes.push(0);
    word_codes.push(97); word_codes.push(117); word_codes.push(116); word_codes.push(117); word_codes.push(109); word_codes.push(110); // "autumn"
    word_codes.push(0);
    word_codes.push(109); word_codes.push(111); word_codes.push(114); word_codes.push(110); word_codes.push(105); word_codes.push(110); word_codes.push(103); // "morning"
    word_codes.push(0);
    word_codes.push(101); word_codes.push(118); word_codes.push(101); word_codes.push(110); word_codes.push(105); word_codes.push(110); word_codes.push(103); // "evening"
    word_codes.push(0);
    word_codes.push(119); word_codes.push(105); word_codes.push(110); word_codes.push(100); word_codes.push(111); word_codes.push(119); // "window"
    word_codes.push(0);
    word_codes.push(118); word_codes.push(105); word_codes.push(108); word_codes.push(108); word_codes.push(97); word_codes.push(103); word_codes.push(101); // "village"
    word_codes.push(0);
    word_codes.push(112); word_codes.push(108); word_codes.push(97); word_codes.push(110); word_codes.push(101); word_codes.push(116); // "planet"
    word_codes.push(0);
    word_codes.push(104); word_codes.push(97); word_codes.push(114); word_codes.push(98); word_codes.push(111); word_codes.push(114); // "harbor"
    word_codes.push(0);
    word_codes.push(109); word_codes.push(101); word_codes.push(97); word_codes.push(100); word_codes.push(111); word_codes.push(119); // "meadow"
    word_codes.push(0);
    word_codes.push(98); word_codes.push(114); word_codes.push(101); word_codes.push(101); word_codes.push(122); word_codes.push(101); // "breeze"
    word_codes.push(0);
    word_codes.push(99); word_codes.push(108); word_codes.push(111); word_codes.push(117); word_codes.push(100); // "cloud"
    word_codes.push(0);
    word_codes.push(115); word_codes.push(116); word_codes.push(111); word_codes.push(114); word_codes.push(109); // "storm"
    word_codes.push(0);
    word_codes.push(116); word_codes.push(104); word_codes.push(117); word_codes.push(110); word_codes.push(100); word_codes.push(101); word_codes.push(114); // "thunder"
    word_codes.push(0);
    word_codes.push(108); word_codes.push(105); word_codes.push(103); word_codes.push(104); word_codes.push(116); word_codes.push(110); word_codes.push(105); word_codes.push(110); word_codes.push(103); // "lightning"
    word_codes.push(0);
    word_codes.push(114); word_codes.push(97); word_codes.push(105); word_codes.push(110); word_codes.push(98); word_codes.push(111); word_codes.push(119); // "rainbow"
    word_codes.push(0);
    word_codes.push(115); word_codes.push(117); word_codes.push(110); word_codes.push(115); word_codes.push(104); word_codes.push(105); word_codes.push(110); word_codes.push(101); // "sunshine"
    word_codes.push(0);
    word_codes.push(109); word_codes.push(111); word_codes.push(111); word_codes.push(110); word_codes.push(108); word_codes.push(105); word_codes.push(103); word_codes.push(104); word_codes.push(116); // "moonlight"
    word_codes.push(0);
    word_codes.push(115); word_codes.push(116); word_codes.push(97); word_codes.push(114); word_codes.push(108); word_codes.push(105); word_codes.push(103); word_codes.push(104); word_codes.push(116); // "starlight"
    word_codes.push(0);
    word_codes.push(102); word_codes.push(105); word_codes.push(114); word_codes.push(101); word_codes.push(102); word_codes.push(108); word_codes.push(121); // "firefly"
    word_codes.push(0);
    word_codes.push(98); word_codes.push(117); word_codes.push(116); word_codes.push(116); word_codes.push(101); word_codes.push(114); word_codes.push(102); word_codes.push(108); word_codes.push(121); // "butterfly"
    word_codes.push(0);
    word_codes.push(100); word_codes.push(114); word_codes.push(97); word_codes.push(103); word_codes.push(111); word_codes.push(110); word_codes.push(102); word_codes.push(108); word_codes.push(121); // "dragonfly"
    word_codes.push(0);
    word_codes.push(108); word_codes.push(97); word_codes.push(100); word_codes.push(121); word_codes.push(98); word_codes.push(117); word_codes.push(103); // "ladybug"
    word_codes.push(0);
    word_codes.push(103); word_codes.push(114); word_codes.push(97); word_codes.push(115); word_codes.push(115); word_codes.push(104); word_codes.push(111); word_codes.push(112); word_codes.push(112); word_codes.push(101); word_codes.push(114); // "grasshopper"
    word_codes.push(0);
    word_codes.push(99); word_codes.push(97); word_codes.push(116); word_codes.push(101); word_codes.push(114); word_codes.push(112); word_codes.push(105); word_codes.push(108); word_codes.push(108); word_codes.push(97); word_codes.push(114); // "caterpillar"
    word_codes.push(0);
    word_codes.push(104); word_codes.push(111); word_codes.push(110); word_codes.push(101); word_codes.push(121); word_codes.push(98); word_codes.push(101); word_codes.push(101); // "honeybee"
    word_codes.push(0);
    word_codes.push(100); word_codes.push(114); word_codes.push(97); word_codes.push(103); word_codes.push(111); word_codes.push(110); // "dragon"
    word_codes.push(0);
    word_codes.push(112); word_codes.push(104); word_codes.push(111); word_codes.push(101); word_codes.push(110); word_codes.push(105); word_codes.push(120); // "phoenix"
    word_codes.push(0);
    word_codes.push(117); word_codes.push(110); word_codes.push(105); word_codes.push(99); word_codes.push(111); word_codes.push(114); word_codes.push(110); // "unicorn"
    word_codes.push(0);
    word_codes.push(103); word_codes.push(114); word_codes.push(105); word_codes.push(102); word_codes.push(102); word_codes.push(105); word_codes.push(110); // "griffin"
    word_codes.push(0);
    word_codes.push(119); word_codes.push(105); word_codes.push(122); word_codes.push(97); word_codes.push(114); word_codes.push(100); // "wizard"
    word_codes.push(0);
    word_codes.push(107); word_codes.push(110); word_codes.push(105); word_codes.push(103); word_codes.push(104); word_codes.push(116); // "knight"
    word_codes.push(0);
    word_codes.push(119); word_codes.push(97); word_codes.push(114); word_codes.push(114); word_codes.push(105); word_codes.push(111); word_codes.push(114); // "warrior"
    word_codes.push(0);
    word_codes.push(104); word_codes.push(101); word_codes.push(97); word_codes.push(108); word_codes.push(101); word_codes.push(114); // "healer"
    word_codes.push(0);
    word_codes.push(97); word_codes.push(114); word_codes.push(99); word_codes.push(104); word_codes.push(101); word_codes.push(114); // "archer"
    word_codes.push(0);
    word_codes.push(114); word_codes.push(111); word_codes.push(103); word_codes.push(117); word_codes.push(101); // "rogue"
    word_codes.push(0);
    word_codes.push(98); word_codes.push(97); word_codes.push(114); word_codes.push(100); // "bard"
    word_codes.push(0);
    word_codes.push(109); word_codes.push(111); word_codes.push(110); word_codes.push(107); // "monk"
    word_codes.push(0);
    word_codes.push(112); word_codes.push(114); word_codes.push(105); word_codes.push(101); word_codes.push(115); word_codes.push(116); // "priest"
    word_codes.push(0);
    word_codes.push(116); word_codes.push(101); word_codes.push(109); word_codes.push(112); word_codes.push(108); word_codes.push(101); // "temple"
    word_codes.push(0);
    word_codes.push(99); word_codes.push(97); word_codes.push(115); word_codes.push(116); word_codes.push(108); word_codes.push(101); // "castle"
    word_codes.push(0);
    word_codes.push(116); word_codes.push(111); word_codes.push(119); word_codes.push(101); word_codes.push(114); // "tower"
    word_codes.push(0);
    word_codes.push(98); word_codes.push(114); word_codes.push(105); word_codes.push(100); word_codes.push(103); word_codes.push(101); // "bridge"
    word_codes.push(0);
    word_codes.push(116); word_codes.push(117); word_codes.push(110); word_codes.push(110); word_codes.push(101); word_codes.push(108); // "tunnel"
    word_codes.push(0);
    word_codes.push(99); word_codes.push(97); word_codes.push(110); word_codes.push(121); word_codes.push(111); word_codes.push(110); // "canyon"
    word_codes.push(0);
    word_codes.push(118); word_codes.push(97); word_codes.push(108); word_codes.push(108); word_codes.push(101); word_codes.push(121); // "valley"
    word_codes.push(0);
    word_codes.push(100); word_codes.push(101); word_codes.push(115); word_codes.push(101); word_codes.push(114); word_codes.push(116); // "desert"
    word_codes.push(0);
    word_codes.push(111); word_codes.push(97); word_codes.push(115); word_codes.push(105); word_codes.push(115); // "oasis"
    word_codes.push(0);
    word_codes.push(105); word_codes.push(115); word_codes.push(108); word_codes.push(97); word_codes.push(110); word_codes.push(100); // "island"
    word_codes.push(0);
    word_codes.push(108); word_codes.push(97); word_codes.push(103); word_codes.push(111); word_codes.push(111); word_codes.push(110); // "lagoon"
    word_codes.push(0);

    // Split the flat codes into per-word starts and lengths at code 0.
    var word_starts: i64[>..] = [];
    var word_lens: i64[>..] = [];
    var start: i64 = 0;
    var scan: i64 = 0;
    while scan < word_codes.len {
        if word_codes[scan] == 0 {
            word_starts.push(start);
            word_lens.push(scan - start);
            start = scan + 1;
        }
        scan = scan + 1;
    }

    // Text: LCG32 seed 4242; append WORDS[next() % 64] + " " until the
    // byte length reaches TEXT_BYTES (the final word may overshoot).
    var state: u64 = 4242;
    var text: i64[>..] = [];
    while text.len < TEXT_BYTES {
        state = lcg_next(state);
        let wi: i64 = (state % 64) as i64;
        let wstart: i64 = word_starts[wi];
        let wlen: i64 = word_lens[wi];
        var j: i64 = 0;
        while j < wlen {
            text.push(word_codes[wstart + j]);
            j = j + 1;
        }
        text.push(32);
    }

    // Fixed merge table: LCG32 seed 777 picks a word, then a position
    // inside it; the pair is the two bytes at that position. Rank r
    // creates token id 256 + r. (See README for why this differs from
    // the naive next() % (256 + r) draw.)
    state = 777;
    var pair_a: i64[>..] = [];
    var pair_b: i64[>..] = [];
    for r in MERGES {
        state = lcg_next(state);
        let wi: i64 = (state % 64) as i64;
        let wstart: i64 = word_starts[wi];
        let wlen: i64 = word_lens[wi];
        state = lcg_next(state);
        let pos: i64 = (state % ((wlen - 1) as u64)) as i64;
        pair_a.push(word_codes[wstart + pos]);
        pair_b.push(word_codes[wstart + pos + 1]);
    }

    // Encode: token ids start as the text bytes; one left-to-right pass
    // per rank merges every non-overlapping occurrence of the pair.
    var toks: i64[>..] = [];
    var copy_idx: i64 = 0;
    while copy_idx < text.len {
        toks.push(text[copy_idx]);
        copy_idx = copy_idx + 1;
    }

    var merged_total: i64 = 0;
    for r in MERGES {
        let a: i64 = pair_a[r];
        let b: i64 = pair_b[r];
        let new_id: i64 = 256 + r;
        var out: i64[>..] = [];
        let n: i64 = toks.len;
        var i: i64 = 0;
        while i < n {
            if i + 1 < n && toks[i] == a && toks[i + 1] == b {
                out.push(new_id);
                i = i + 2;
                merged_total = merged_total + 1;
            } else {
                out.push(toks[i]);
                i = i + 1;
            }
        }
        toks = copy(out);
    }

    // Fold the encoded ids.
    var h: i64 = 0;
    for tok in toks {
        h = (h * 31 + tok) % MOD;
    }

    // Decode by iterative expansion over an explicit stack, then fold
    // both byte sequences and compare them (and the bytes themselves).
    var stack: i64[>..] = [];
    let cap: i64 = toks.len * 2 + 64;
    for s in cap {
        stack.push(0);
    }

    var decoded: i64[>..] = [];
    var sp: i64 = 0;
    for tok in toks {
        stack[sp] = tok;
        sp = sp + 1;
        while sp > 0 {
            sp = sp - 1;
            let x: i64 = stack[sp];
            if x < 256 {
                decoded.push(x);
            } else {
                stack[sp] = pair_b[x - 256];
                sp = sp + 1;
                stack[sp] = pair_a[x - 256];
                sp = sp + 1;
            }
        }
    }

    var decoded_match: i64 = 1;
    var h_text: i64 = 0;
    var h_decoded: i64 = 0;
    if decoded.len != text.len {
        decoded_match = 0;
    } else {
        var i: i64 = 0;
        while i < text.len {
            h_text = (h_text * 31 + text[i]) % MOD;
            h_decoded = (h_decoded * 31 + decoded[i]) % MOD;
            if text[i] != decoded[i] {
                decoded_match = 0;
            }
            i = i + 1;
        }
        if h_text != h_decoded {
            decoded_match = 0;
        }
    }

    print(toks.len);
    print(h);
    print(merged_total);
    print(decoded_match);
}
