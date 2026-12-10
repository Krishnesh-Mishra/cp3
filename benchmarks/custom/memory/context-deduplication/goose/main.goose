// context-deduplication (goose entry) -- 4,000 conversations sharing one
// 64 KiB PROMPT placed once in a long-lived byte pool; every 100th is
// mutated to PROMPT+"|suffix-"+id (the new bytes are appended to the pool
// and only that conversation's slice is repointed); rolling hash over
// every 50th conversation's full prompt. Output: mutated count, then
// hash. See ../README.md.
//
// Build:  goose build -o context-deduplication.exe main.goose
// Run:    context-deduplication.exe
//
// Goose has no owning string or object type: a Goose string is a
// `const u8[:]` slice into a longer-lived buffer (see
// dsa-map/hash-string-int), and conversations are pool structs (see
// memory/cyclic-object-graph). Each Conversation therefore stores the
// (off, len) of its prompt slice in the one bytes pool, in the pool-index
// idiom: assignment shares the single prompt bytes, and only a mutation
// appends a fresh prompt copy to the pool. That slice-sharing is the
// honest Goose spelling of the workload, documented in the README.

import std;

let PROMPT_LEN: i64 = 65536;
let CONVS: i64 = 4000;
let MOD: i64 = 1000003;

struct Conversation {
    id: i64,
    off: i64,
    len: i64,
}

var bytes: u8[>..] = [];
var convs: Conversation[>..] = [];

fn main() {
    // The one shared PROMPT: bytes[0..PROMPT_LEN].
    var i: i64 = 0;
    while i < PROMPT_LEN {
        bytes.push((32 + ((i * 31) % 95)) as u8);
        i += 1;
    }

    // Every conversation initially slices the same prompt region.
    var c: i64 = 0;
    while c < CONVS {
        convs.push(Conversation { id: c, off: 0, len: PROMPT_LEN });
        c += 1;
    }

    // Mutate every 100th: append PROMPT + "|suffix-" + decimal id as new
    // pool bytes and repoint only that conversation's slice.
    var mutated: i64 = 0;
    var m: i64 = 0;
    while m < CONVS {
        let newOff: i64 = bytes.len;
        var j: i64 = 0;
        while j < PROMPT_LEN {
            bytes.push(bytes[j]);
            j += 1;
        }
        bytes.push(124); // |
        bytes.push(115); // s
        bytes.push(117); // u
        bytes.push(102); // f
        bytes.push(102); // f
        bytes.push(105); // i
        bytes.push(120); // x
        bytes.push(45); // -

        var digits: u8[>..] = [];
        var tmp: i64 = m;
        if tmp == 0 {
            digits.push(48); // 0
        }
        while tmp > 0 {
            digits.push((48 + (tmp % 10)) as u8);
            tmp = tmp / 10;
        }
        var d: i64 = 0;
        while d < digits.len {
            bytes.push(digits[digits.len - 1 - d]);
            d += 1;
        }

        convs[m].off = newOff;
        convs[m].len = PROMPT_LEN + 8 + digits.len;
        mutated += 1;
        m += 100;
    }

    var h: i64 = 0;
    var s: i64 = 0;
    while s < CONVS {
        let conv = convs[s];
        var j: i64 = 0;
        while j < conv.len {
            h = (h * 31 + bytes[conv.off + j]) % MOD;
            j += 1;
        }
        s += 50;
    }

    print(mutated);
    print(h);
}
