// state-hibernate-resume (goose entry) -- 40,000 state records hibernate to
// an NDJSON tmpfile and resume, 3 cycles.
//
// Same workload, same constants and same output as every other entry.
// Records are Rec values {id, state, hist[24], pending[6]}. Each cycle
// writes every record as one compact JSON line to the fixed
// working-directory file state-hibernate.tmp, drops the in-memory list,
// reads the file back, parses each line, and advances
// state = (state * 31 + sum(hist) + pending length) % 1000000007.
// The file is deleted after each cycle. Prints one integer: the sum of all
// states modulo 1000000007 after 3 cycles.
//
// Like the other Goose entries that consume JSON text (see json-post-route),
// this entry formats the fixed int-only NDJSON line directly and scans the
// integers back in field order, rather than using the json module's reader.
// The bytes written and the values parsed are identical to the JSON lines
// the other entries produce.

import std;
import os;

struct Rec {
    id: i64,
    state: i64,
    hist: i64[..24],
    pending: i64[..6],
}

var recs: Rec[>..] = [];

fn main() {
    let recordCount: i64 = 40000;
    let hist_n: i64 = 24;
    let pend_n: i64 = 6;
    let cycles: i64 = 3;
    let mod: i64 = 1000000007;

    for i in recordCount {
        var r = Rec { id: i, state: (i * 31 + 7) % mod, hist: [], pending: [] };
        for j in hist_n {
            r.hist.push(((i + 1) * (j + 3) + 17 * j + 5) % 100);
        }
        for k in pend_n {
            r.pending.push(((i + 1) * (k + 7) + 29 * k + 3) % 50);
        }
        recs.push(r);
    }

    for cycle in cycles {
        var out: u8[>..] = [];
        for r in recs {
            out.append("{\"id\":");
            format_int(out, r.id, 10, 0, ' ');
            out.append(",\"state\":");
            format_int(out, r.state, 10, 0, ' ');
            out.append(",\"hist\":[");
            for j in r.hist.len {
                if j > 0 { out.push(','); }
                format_int(out, r.hist[j], 10, 0, ' ');
            }
            out.append("],\"pending\":[");
            for k in r.pending.len {
                if k > 0 { out.push(','); }
                format_int(out, r.pending[k], 10, 0, ' ');
            }
            out.append("]}\n");
        }
        let wrote = write_file("state-hibernate.tmp", out[..]);
        if !wrote { print("write failed"); return; }

        var back: u8[>..] = [];
        let read_ok = read_file("state-hibernate.tmp", back);
        if !read_ok { print("read failed"); return; }

        // Parse the fixed-format lines: scan the integers of each line in
        // field order (id, state, hist[0..24), pending[0..6)). Every value
        // this workload emits is >= 0, and the keys contain no digits.
        var next: Rec[>..] = [];
        var pos: i64 = 0;
        while pos < back.len {
            var cur = Rec { id: 0, state: 0, hist: [], pending: [] };
            var field: i64 = 0;
            while pos < back.len && back[pos] != '\n' {
                let c = back[pos];
                pos += 1;
                if c >= '0' && c <= '9' {
                    var v: i64 = c - '0';
                    while pos < back.len && back[pos] >= '0' && back[pos] <= '9' {
                        v = v * 10 + (back[pos] - '0');
                        pos += 1;
                    }
                    if field == 0 {
                        cur.id = v;
                    } else if field == 1 {
                        cur.state = v;
                    } else if field < 2 + hist_n {
                        cur.hist.push(v);
                    } else {
                        cur.pending.push(v);
                    }
                    field += 1;
                }
            }
            if pos < back.len { pos += 1; }
            if field > 0 {
                var sum_hist: i64 = 0;
                for v in cur.hist { sum_hist += v; }
                cur.state = (cur.state * 31 + sum_hist + cur.pending.len) % mod;
                next.push(cur);
            }
        }
        let deleted = delete_file("state-hibernate.tmp");
        if !deleted { print("delete failed"); return; }
        recs = copy(next);
    }

    var total: i64 = 0;
    for r in recs {
        total = (total + r.state) % mod;
    }
    print(total);
}
