// sse-stream-parser (rust entry) -- build 300,000 SSE events in memory, feed
// them to a streaming parser in LCG-sized chunks, hand-extract id+score from
// each `data:` payload, and fold id+score. Rust std has no JSON parser, so
// (no serde_json: stdlib only) the payload fields are extracted with a small
// scan for the `"id":` / `"score":` integer fields; the functional result is
// identical to the stdlib-parser entries.
//
// Event N (0-indexed): "id: N\n" + "data: {payload}\n" + "\n" where
// payload = {"id":N,"v":"t{N%1000}","score":(N*37)%100000} (compact, no spaces).
// Chunk sizes: LCG32 seed 12345, a=1664525, c=1013904223, size=1+(next()%113).
// Parser: buffer string + start offset; append chunk; repeatedly find "\n\n"
// from start; extract the data: payload; h=(h*31+id+score)%1000003, count++.
// Compaction: after a chunk, if start>65536: buffer.drain(..start), start=0
// (the String equivalent of buffer=buffer[start:]).
// At the end, flush any remaining non-empty event.
//
// Build:  rustc -C opt-level=3 -o sse-stream-parser.exe main.rs
// Run:    sse-stream-parser.exe
//
// Expected output (two lines):
// 300000
// 150657

const EVENTS: i64 = 300_000;
const MOD: i64 = 1_000_003;
const COMPACT_AT: usize = 65_536;

fn build_text() -> String {
    let mut out = String::with_capacity(16_811_450);
    for n in 0..EVENTS {
        let score = (n * 37) % 100000;
        out.push_str("id: ");
        out.push_str(&n.to_string());
        out.push_str("\ndata: {\"id\":");
        out.push_str(&n.to_string());
        out.push_str(",\"v\":\"t");
        out.push_str(&(n % 1000).to_string());
        out.push_str("\",\"score\":");
        out.push_str(&score.to_string());
        out.push_str("}\n\n");
    }
    out
}

// Value of the integer field whose marker (e.g. "\"id\":") starts the scan;
// digits only, matching the integer-only payload format.
fn extract_int(payload: &str, marker: &str) -> i64 {
    let start = payload.find(marker).unwrap() + marker.len();
    let bytes = payload.as_bytes();
    let mut value: i64 = 0;
    let mut i = start;
    while i < bytes.len() {
        let c = bytes[i];
        if !c.is_ascii_digit() {
            break;
        }
        value = value * 10 + (c - b'0') as i64;
        i += 1;
    }
    value
}

fn payload_id_score(payload: &str) -> (i64, i64) {
    (extract_int(payload, "\"id\":"), extract_int(payload, "\"score\":"))
}

fn main() {
    let text = build_text();
    let text_len = text.len();

    let mut h: i64 = 0;
    let mut count: i64 = 0;
    let mut buf = String::new();
    let mut start: usize = 0;
    let mut pos: usize = 0;
    let mut state: u32 = 12345;

    while pos < text_len {
        state = state.wrapping_mul(1664525).wrapping_add(1013904223);
        let mut size = 1 + (state % 113) as usize;
        if pos + size > text_len {
            size = text_len - pos;
        }
        buf.push_str(&text[pos..pos + size]);
        pos += size;

        loop {
            let rel = match buf[start..].find("\n\n") {
                Some(r) => r,
                None => break,
            };
            let idx = start + rel;
            // Extract id/score into owned values before any buffer mutation.
            let (id, score) = {
                let event = &buf[start..idx];
                let d = event.find("data: ").unwrap();
                let payload = &event[d + 6..];
                payload_id_score(payload)
            };
            h = (h * 31 + id + score) % MOD;
            count += 1;
            start = idx + 2;
        }

        if start > COMPACT_AT {
            buf.drain(..start);
            start = 0;
        }
    }

    if start < buf.len() {
        let (id, score) = {
            let event = &buf[start..];
            let d = event.find("data: ").unwrap();
            let payload = &event[d + 6..];
            payload_id_score(payload)
        };
        h = (h * 31 + id + score) % MOD;
        count += 1;
    }

    println!("{}", count);
    println!("{}", h);
}
