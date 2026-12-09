import std;

// Uniform representation: the text is an i64 code array (one code per
// character), built word by word with a single space code 32 between
// words. No string is ever materialised; split/join/replace/indexOf
// below are hand-written loops over these code arrays.
fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

fn build() -> i64[>..] {
    var r: u64 = 12345;
    var text: i64[>..] = [];
    for w in 20000 {
        if w > 0 { text.push(32); }
        r = xs_next(r);
        let len: i64 = 3 + (r % 8) as i64;
        for j in len {
            r = xs_next(r);
            text.push(97 + (r % 26) as i64);
        }
    }
    return text;
}

fn main() {
    var text = build();
    var total: i64 = 0;

    // split: hand scan on space code 32; parts are the maximal runs
    // between spaces (single spaces, so no empty parts). Record each
    // part's start/length and fold len, first code, last code.
    var starts: i64[>..] = [];
    var lens: i64[>..] = [];
    let n: i64 = text.len;
    var i: i64 = 0;
    while i < n {
        if text[i] == 32 {
            i += 1;
            continue;
        }
        let start: i64 = i;
        while i < n && text[i] != 32 {
            i += 1;
        }
        let len: i64 = i - start;
        starts.push(start);
        lens.push(len);
        total = (total * 31 + len) % 65521;
        total = (total * 31 + text[start]) % 65521;
        total = (total * 31 + text[start + len - 1]) % 65521;
    }
    let parts: i64 = starts.len;

    // join: hand copy of the parts into a new code array with '-'
    // code 45 between parts; fold the joined length, then every code.
    var joined: i64[>..] = [];
    for p in parts {
        if p > 0 { joined.push(45); }
        for k in lens[p] {
            joined.push(text[starts[p] + k]);
        }
    }
    total = (total * 31 + joined.len) % 65521;
    for c in joined {
        total = (total * 31 + c) % 65521;
    }

    // indexOf on the ORIGINAL text array: hand search for the pattern
    // codes [116, 104, 101] ("the"), counting overlapping occurrences.
    // Fold the first index (-1 folds as 0), then the count.
    var first: i64 = -1;
    var count: i64 = 0;
    i = 0;
    while i + 3 <= n {
        if text[i] == 116 && text[i + 1] == 104 && text[i + 2] == 101 {
            if first == -1 { first = i; }
            count += 1;
        }
        i += 1;
    }
    let fold_first: i64 = if first >= 0 { first } else { 0 };
    total = (total * 31 + fold_first) % 65521;
    total = (total * 31 + count) % 65521;

    // replace: hand rewrite of code 101 ('e') to 69 ('E') in the joined
    // array in place, counting replacements; fold the count, then roll
    // every code of the replaced array into the total.
    var repl: i64 = 0;
    for j in joined.len {
        if joined[j] == 101 {
            joined[j] = 69;
            repl += 1;
        }
    }
    total = (total * 31 + repl) % 65521;
    for c in joined {
        total = (total * 31 + c) % 65521;
    }

    print(parts);
    print(total);
}
