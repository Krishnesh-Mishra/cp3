import std;

// prompt-context-builder (goose entry) -- simulated chat prompt context:
// an 8192-byte system buffer, a sliding window of at most 400 messages
// (oldest evicted), and every 25 steps a hand-written serialization of
// the whole context into one growable byte buffer. The escape rule is
// backslash -> "\\" and quote -> "\"; no JSON library is used for
// serialization. Same workload and output as every other entry (see the
// case README). Goose spells text as u8 buffers (the spelling the other
// goose string entries use), so the parts-plus-join serializer is a byte
// buffer appended to directly. Goose also rejects resizable values as
// array elements ("array elements may not be resizable: Msg"), so the
// window is one preallocated flat pool of 400 fixed 768-byte slots (the
// longest possible message is 512 + 1 + 255) plus a length per slot,
// addressed in logical order through a head/count ring -- the observable
// window contents and eviction order are exactly as in every entry.

const SYSTEM_LEN: i64 = 8192;
const WINDOW: i64 = 400;
const STEPS: i64 = 30000;
const MOD: i64 = 1000000007;
const SLOT: i64 = 768;

// Append s to out with the escape rule written out: a backslash before
// every '"' or '\\'. Runs between specials are appended as one slice.
fn append_escaped(out: u8[>..]&, s: u8[:]) {
    var start: i64 = 0;
    var i: i64 = 0;
    while i < s.len {
        let c = s[i];
        if c == '"' || c == '\\' {
            if i > start {
                out.append(s[start..i]);
            }
            out.push('\\');
            out.push(c);
            start = i + 1;
        }
        i += 1;
    }
    if start < s.len {
        out.append(s[start..]);
    }
}

fn main() {
    var system: u8[>..] = [];
    var i: i64 = 0;
    while i < SYSTEM_LEN {
        system.push((32 + ((i * 31) % 95)) as u8);
        i += 1;
    }

    var pool: u8[>..] = [];
    var lens: i64[>..] = [];
    var head: i64 = 0;
    var count: i64 = 0;
    i = 0;
    while i < WINDOW * SLOT {
        pool.push(0);
        i += 1;
    }
    i = 0;
    while i < WINDOW {
        lens.push(0);
        i += 1;
    }

    var total: i64 = 0;
    var s: i64 = 0;
    while s < STEPS {
        let start: i64 = (s * 7919) % (SYSTEM_LEN - 512);
        let tool_len: i64 = 128 + (s % 128);
        var slot: i64 = head;
        if count < WINDOW {
            slot = (head + count) % WINDOW;
        }
        let off: i64 = slot * SLOT;
        var t: i64 = 0;
        while t < 512 {
            pool[off + t] = system[start + t];
            t += 1;
        }
        pool[off + 512] = '|';
        t = 0;
        while t < tool_len {
            pool[off + 513 + t] = (32 + (((s * 131 + t * 17) % 95))) as u8;
            t += 1;
        }
        lens[slot] = 513 + tool_len;
        if count < WINDOW {
            count += 1;
        } else {
            head = (head + 1) % WINDOW;
        }
        if s % 25 == 24 {
            var out: u8[>..] = [];
            out.append("{\"system\":\"");
            append_escaped(out, system[..]);
            out.append("\",\"messages\":[");
            var k: i64 = 0;
            while k < count {
                let mslot: i64 = (head + k) % WINDOW;
                let moff: i64 = mslot * SLOT;
                let mlen: i64 = lens[mslot];
                if k > 0 {
                    out.push(',');
                }
                out.push('"');
                append_escaped(out, pool[moff..moff + mlen]);
                out.push('"');
                k += 1;
            }
            out.append("]}");
            total = (total + out.len * 31 + out[0] +
                     out[out.len - 1]) % MOD;
        }
        s += 1;
    }
    print(total);
}
