// json-stream-incremental (goose entry) -- feed a 7,804,373-byte JSON array
// text to a hand-written incremental scanner in 64-byte fragments, extract
// each record object when its closing brace completes, hand-extract its
// fields from the record bytes, and fold them.
//
// Goose's stdlib JSON surface is not used for the scan: the scanner state
// transitions are the shared pseudocode in the task README, and the single
// completed record is read by finding "id":, "score":, "name":" and
// "tags":[ in its bytes (stdlib find) and reading the unsigned integers and
// quoted-string lengths there.
//
// Build: goose build -o json-stream-incremental.exe main.goose
// Run:   json-stream-incremental.exe
//
// Expected output: 647211,120000.
import std;
import os;

let RECORDS = 120000;
let FRAG = 64;
let MOD = 1000003;

var g_rec: u8[>..] = [];
var g_h: i64 = 0;
var g_count: i64 = 0;

// Unsigned integer at position p in g_rec.
fn parse_uint(p: i64) -> i64 {
    var v: i64 = 0;
    var k = p;
    while k < g_rec.len && g_rec[k] >= '0' && g_rec[k] <= '9' {
        v = v * 10 + (g_rec[k] - '0');
        k += 1;
    }
    return v;
}

// Fold the completed record currently in g_rec: locate each field pattern,
// read its integer or quoted-string length(s), apply the shared fold.
fn fold_rec() {
    let id = parse_uint(find(g_rec[..], "\"id\":") + 5);
    let score = parse_uint(find(g_rec[..], "\"score\":") + 8);

    var name_len: i64 = 0;
    var p = find(g_rec[..], "\"name\":\"") + 8;
    while p < g_rec.len && g_rec[p] != '"' {
        name_len += 1;
        p += 1;
    }

    var tag_sum: i64 = 0;
    var tp = find(g_rec[..], "\"tags\":[") + 8;
    while tp < g_rec.len && g_rec[tp] != ']' {
        if g_rec[tp] == '"' {
            tp += 1;
            let tag_start = tp;
            while tp < g_rec.len && g_rec[tp] != '"' {
                tp += 1;
            }
            tag_sum += tp - tag_start;
        }
        tp += 1;
    }

    g_h = (g_h * 31 + id + score + name_len + tag_sum) % MOD;
    g_count += 1;
}

fn clear_rec() {
    while g_rec.len > 0 {
        g_rec.pop();
    }
}

fn main() {
    var text: u8[>..] = [];
    text.append("[");
    for n in RECORDS {
        if n > 0 {
            text.push(',');
        }
        text.append("{\"id\":");
        format(text, n);
        text.append(",\"score\":");
        format(text, (n * 29) % 100000);
        text.append(",\"name\":\"item-");
        format(text, n);
        text.append("\",\"tags\":[\"a\",\"bb\"]}");
    }
    text.append("]");

    var depth: i64 = 0;
    var in_str = false;
    var esc = false;
    var in_rec = false;

    var off: i64 = 0;
    while off < text.len {
        var end = off + FRAG;
        if end > text.len {
            end = text.len;
        }
        var k = off;
        while k < end {
            let c = text[k];
            if in_rec {
                g_rec.push(c);
            }
            if in_str {
                if esc {
                    esc = false;
                } else if c == '\\' {
                    esc = true;
                } else if c == '"' {
                    in_str = false;
                }
            } else {
                if c == '"' {
                    in_str = true;
                    esc = false;
                } else if c == '{' {
                    if depth == 1 && !in_rec {
                        in_rec = true;
                        clear_rec();
                        g_rec.push(c);
                    }
                    depth += 1;
                } else if c == '[' {
                    depth += 1;
                } else if c == '}' {
                    depth -= 1;
                    if in_rec && depth == 1 {
                        fold_rec();
                        in_rec = false;
                        clear_rec();
                    }
                } else if c == ']' {
                    depth -= 1;
                }
            }
            k += 1;
        }
        off = end;
    }

    var out: u8[>..] = [];
    format(out, g_h);
    out.push(44);
    format(out, g_count);
    out.push(10);
    write_stdout(out[..]);
    flush_stdout();
}
