// sse-stream-parser (goose entry) -- build 300,000 SSE events in memory, feed
// them to a streaming parser in LCG-sized chunks, hand-extract id+score from
// each `data:` payload, and fold id+score. Goose strings are byte buffers
// (u8 arrays), so the buffer/append/find/slice steps below are the byte-array
// forms of the same algorithm every other entry uses; the payload integers
// are extracted with the same small scan as the Java/Rust/C++ entries and
// the functional result is identical.
//
// Event N (0-indexed): "id: N\n" + "data: {payload}\n" + "\n" where
// payload = {"id":N,"v":"t{N%1000}","score":(N*37)%100000} (compact, no spaces).
// Chunk sizes: LCG32 seed 12345, a=1664525, c=1013904223, size=1+(next()%113).
// Parser: buffer + start offset; append chunk; repeatedly find "\n\n" from
// start; extract the data: payload; h=(h*31+id+score)%1000003, count++.
// Compaction: after a chunk, if start>65536: buffer=buffer[start..], start=0.
// At the end, flush any remaining non-empty event.
//
// Expected output (two lines):
// 300000
// 150657

import std;

fn append_int(b: u8[>..]&, v: i64) {
    if v == 0 {
        b.push(48);
        return;
    }
    var rev: i64[8] = [0, 0, 0, 0, 0, 0, 0, 0];
    var rev_len: i64 = 0;
    var t: i64 = v;
    while t > 0 {
        rev[rev_len] = 48 + (t % 10);
        rev_len = rev_len + 1;
        t = t / 10;
    }
    var k: i64 = rev_len - 1;
    while k >= 0 {
        b.push(rev[k] as u8);
        k = k - 1;
    }
}

// Value of the integer field whose marker (e.g. "\"id\":") starts the scan;
// digits only, matching the integer-only payload format.
fn extract_int(codes: u8[:], marker: u8[:]) -> i64 {
    var at: i64 = -1;
    var i: i64 = 0;
    while i + marker.len <= codes.len {
        var eq: bool = true;
        var j: i64 = 0;
        while j < marker.len {
            if codes[i + j] != marker[j] {
                eq = false;
            }
            j = j + 1;
        }
        if eq {
            at = i;
            break;
        }
        i = i + 1;
    }
    var value: i64 = 0;
    var p: i64 = at + marker.len;
    while p < codes.len {
        let c = codes[p];
        if c >= '0' && c <= '9' {
            value = value * 10 + ((c as i64) - 48);
            p = p + 1;
        } else {
            p = codes.len;
        }
    }
    return value;
}

// Fold one completed event codes[lo..hi] (without the blank-line separator)
// into h and return the new h.
fn fold_event(codes: u8[:], lo: i64, hi: i64, h: i64) -> i64 {
    var d: i64 = -1;
    var j: i64 = lo;
    while j + 6 <= hi {
        if codes[j] == 'd' && codes[j + 1] == 'a' && codes[j + 2] == 't'
            && codes[j + 3] == 'a' && codes[j + 4] == ':' && codes[j + 5] == ' ' {
            d = j;
            break;
        }
        j = j + 1;
    }
    if d < 0 {
        return h;
    }
    let payload = codes[d + 6..hi];
    let id: i64 = extract_int(payload, "\"id\":");
    let score: i64 = extract_int(payload, "\"score\":");
    return (h * 31 + id + score) % 1000003;
}

fn main() {
    var text: u8[>..] = [];
    var n: i64 = 0;
    while n < 300000 {
        text.append("id: ");
        append_int(text, n);
        text.append("\ndata: {\"id\":");
        append_int(text, n);
        text.append(",\"v\":\"t");
        append_int(text, n % 1000);
        text.append("\",\"score\":");
        append_int(text, (n * 37) % 100000);
        text.append("}\n\n");
        n = n + 1;
    }
    let text_len: i64 = text.len;

    var h: i64 = 0;
    var count: i64 = 0;
    var buf: u8[>..] = [];
    var start: i64 = 0;
    var pos: i64 = 0;
    // LCG32 held in u64 with an explicit 2^32 modulus after each step, so the
    // state sequence is exactly the uint32 one.
    var state: u64 = 12345;

    while pos < text_len {
        state = (state * 1664525 + 1013904223) % 4294967296;
        var size: i64 = 1 + ((state % 113) as i64);
        if pos + size > text_len {
            size = text_len - pos;
        }
        var k: i64 = 0;
        while k < size {
            buf.push(text[pos + k]);
            k = k + 1;
        }
        pos = pos + size;

        while true {
            var idx: i64 = -1;
            var i: i64 = start;
            while i + 1 < buf.len {
                if buf[i] == '\n' && buf[i + 1] == '\n' {
                    idx = i;
                    break;
                }
                i = i + 1;
            }
            if idx < 0 {
                break;
            }
            h = fold_event(buf, start, idx, h);
            count = count + 1;
            start = idx + 2;
        }

        if start > 65536 {
            var nb: u8[>..] = [];
            var i: i64 = start;
            while i < buf.len {
                nb.push(buf[i]);
                i = i + 1;
            }
            buf = copy(nb);
            start = 0;
        }
    }

    if start < buf.len {
        h = fold_event(buf, start, buf.len, h);
        count = count + 1;
    }

    print(count);
    print(h);
}
