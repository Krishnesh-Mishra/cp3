// state-hibernate-resume (rust entry) -- 40,000 state records hibernate to an
// NDJSON tmpfile and resume, 3 cycles.
//
// Build:  rustc -O main.rs -o state-hibernate-resume.exe
// Run:    state-hibernate-resume.exe
//
// Same workload, same constants and same output as every other entry. Records
// are Rec values {id, state, hist[24], pending[6]}. Each cycle writes every
// record as one compact JSON line to the fixed working-directory file
// state-hibernate.tmp, drops the in-memory Vec, reads the file back, parses
// each line, and advances
// state = (state * 31 + sum(hist) + pending length) % 1000000007.
// The file is removed after each cycle. Prints one integer: the sum of all
// states modulo 1000000007 after 3 cycles.
//
// Rust's standard library has no JSON surface (the json-roundtrip case omits
// this row for that reason), so this entry formats the fixed int-only NDJSON
// line directly and scans the integers back in field order. The bytes written
// and the values parsed are identical to the JSON lines the other entries
// produce.

use std::fs;

const RECORDS: usize = 40000;
const HIST_N: usize = 24;
const PEND_N: usize = 6;
const CYCLES: usize = 3;
const MOD: i64 = 1000000007;
const FILE: &str = "state-hibernate.tmp";

#[derive(Clone)]
struct Rec {
    id: i64,
    state: i64,
    hist: [i64; HIST_N],
    pending: [i64; PEND_N],
}

fn line(r: &Rec, out: &mut String) {
    out.push_str("{\"id\":");
    out.push_str(&r.id.to_string());
    out.push_str(",\"state\":");
    out.push_str(&r.state.to_string());
    out.push_str(",\"hist\":[");
    for (j, v) in r.hist.iter().enumerate() {
        if j > 0 {
            out.push(',');
        }
        out.push_str(&v.to_string());
    }
    out.push_str("],\"pending\":[");
    for (k, v) in r.pending.iter().enumerate() {
        if k > 0 {
            out.push(',');
        }
        out.push_str(&v.to_string());
    }
    out.push_str("]}\n");
}

// Scan the 32 integers of one fixed-format line in field order:
// id, state, hist[0..24), pending[0..6). Every value this workload emits
// is >= 0, and the keys contain no digits.
fn parse_line(text: &str) -> Rec {
    let mut values = [0i64; 32];
    let mut n = 0usize;
    let bytes = text.as_bytes();
    let mut i = 0usize;
    while i < bytes.len() {
        let c = bytes[i];
        if c >= b'0' && c <= b'9' {
            let mut v: i64 = 0;
            while i < bytes.len() && bytes[i] >= b'0' && bytes[i] <= b'9' {
                v = v * 10 + (bytes[i] - b'0') as i64;
                i += 1;
            }
            values[n] = v;
            n += 1;
        } else {
            i += 1;
        }
    }
    let mut hist = [0i64; HIST_N];
    for j in 0..HIST_N {
        hist[j] = values[2 + j];
    }
    let mut pending = [0i64; PEND_N];
    for k in 0..PEND_N {
        pending[k] = values[2 + HIST_N + k];
    }
    Rec {
        id: values[0],
        state: values[1],
        hist,
        pending,
    }
}

fn main() {
    let mut records: Vec<Rec> = Vec::with_capacity(RECORDS);
    for i in 0..RECORDS {
        let ii = i as i64;
        let mut hist = [0i64; HIST_N];
        for j in 0..HIST_N {
            let jj = j as i64;
            hist[j] = ((ii + 1) * (jj + 3) + 17 * jj + 5) % 100;
        }
        let mut pending = [0i64; PEND_N];
        for k in 0..PEND_N {
            let kk = k as i64;
            pending[k] = ((ii + 1) * (kk + 7) + 29 * kk + 3) % 50;
        }
        records.push(Rec {
            id: ii,
            state: (ii * 31 + 7) % MOD,
            hist,
            pending,
        });
    }

    for _ in 0..CYCLES {
        let mut text = String::with_capacity(records.len() * 200);
        for r in &records {
            line(r, &mut text);
        }
        fs::write(FILE, &text).expect("write failed");
        let read = fs::read_to_string(FILE).expect("read failed");
        let mut next: Vec<Rec> = Vec::with_capacity(records.len());
        for text_line in read.lines() {
            if text_line.is_empty() {
                continue;
            }
            let mut r = parse_line(text_line);
            let sum_hist: i64 = r.hist.iter().sum();
            r.state = (r.state * 31 + sum_hist + PEND_N as i64) % MOD;
            next.push(r);
        }
        fs::remove_file(FILE).expect("remove failed");
        records = next;
    }

    let mut total: i64 = 0;
    for r in &records {
        total = (total + r.state) % MOD;
    }
    println!("{}", total);
}
