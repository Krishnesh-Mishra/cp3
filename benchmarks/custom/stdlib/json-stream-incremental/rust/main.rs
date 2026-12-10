// json-stream-incremental (rust entry) -- feed a 7,804,373-byte JSON array
// text to a hand-written incremental scanner in 64-byte fragments, extract
// each record object when its closing brace completes, hand-extract its
// fields from the record substring, and fold them.
//
// Rust's standard library has no JSON parser, so no JSON library is used:
// the hand extraction below finds "id":, "score":, "name":" and "tags":[
// in the single completed record and reads the unsigned integers and
// quoted-string lengths there (see README). The scanner state transitions
// are the shared pseudocode in the README.
//
// Build: rustc -O -o json-stream-incremental.exe main.rs
// Run:   json-stream-incremental.exe
//
// Expected output: 647211,120000.

const RECORDS: i64 = 120_000;
const FRAG: usize = 64;
const MOD: i64 = 1_000_003;

fn build_text() -> String {
    let mut out = String::with_capacity(7_900_000);
    out.push('[');
    for n in 0..RECORDS {
        if n > 0 {
            out.push(',');
        }
        out.push_str("{\"id\":");
        out.push_str(&n.to_string());
        out.push_str(",\"score\":");
        out.push_str(&((n * 29) % 100000).to_string());
        out.push_str(",\"name\":\"item-");
        out.push_str(&n.to_string());
        out.push_str("\",\"tags\":[\"a\",\"bb\"]}");
    }
    out.push(']');
    out
}

fn find_subslice(haystack: &[u8], needle: &[u8]) -> usize {
    haystack
        .windows(needle.len())
        .position(|w| w == needle)
        .unwrap()
}

// Unsigned integer immediately after pat in s.
fn parse_uint_after(s: &[u8], pat: &[u8]) -> i64 {
    let mut p = find_subslice(s, pat) + pat.len();
    let mut v: i64 = 0;
    while p < s.len() && s[p] >= b'0' && s[p] <= b'9' {
        v = v * 10 + (s[p] - b'0') as i64;
        p += 1;
    }
    v
}

// Length of the quoted string immediately after pat in s.
fn quoted_len_after(s: &[u8], pat: &[u8]) -> i64 {
    let start = find_subslice(s, pat) + pat.len();
    let mut p = start;
    while p < s.len() && s[p] != b'"' {
        p += 1;
    }
    (p - start) as i64
}

// Sum of the lengths of the quoted strings in the tags array of s.
fn tag_len_sum(s: &[u8]) -> i64 {
    let pat: &[u8] = b"\"tags\":[";
    let mut p = find_subslice(s, pat) + pat.len();
    let mut sum: i64 = 0;
    while p < s.len() && s[p] != b']' {
        if s[p] == b'"' {
            let start = p + 1;
            let mut q = start;
            while q < s.len() && s[q] != b'"' {
                q += 1;
            }
            sum += (q - start) as i64;
            p = q + 1;
        } else {
            p += 1;
        }
    }
    sum
}

fn main() {
    let text = build_text();
    let bytes = text.as_bytes();

    let mut depth: i64 = 0;
    let mut in_str = false;
    let mut esc = false;
    let mut in_rec = false;
    let mut rec: Vec<u8> = Vec::with_capacity(128);
    let mut h: i64 = 0;
    let mut count: i64 = 0;

    let mut off: usize = 0;
    while off < bytes.len() {
        let end = core::cmp::min(off + FRAG, bytes.len());
        for &c in &bytes[off..end] {
            if in_rec {
                rec.push(c);
            }
            if in_str {
                if esc {
                    esc = false;
                } else if c == b'\\' {
                    esc = true;
                } else if c == b'"' {
                    in_str = false;
                }
            } else if c == b'"' {
                in_str = true;
                esc = false;
            } else if c == b'{' {
                if depth == 1 && !in_rec {
                    in_rec = true;
                    rec.clear();
                    rec.push(c);
                }
                depth += 1;
            } else if c == b'[' {
                depth += 1;
            } else if c == b'}' {
                depth -= 1;
                if in_rec && depth == 1 {
                    let id = parse_uint_after(&rec, b"\"id\":");
                    let score = parse_uint_after(&rec, b"\"score\":");
                    let name_len = quoted_len_after(&rec, b"\"name\":\"");
                    let tag_sum = tag_len_sum(&rec);
                    h = (h * 31 + id + score + name_len + tag_sum) % MOD;
                    count += 1;
                    in_rec = false;
                    rec.clear();
                }
            } else if c == b']' {
                depth -= 1;
            }
        }
        off = end;
    }

    println!("{},{}", h, count);
}
