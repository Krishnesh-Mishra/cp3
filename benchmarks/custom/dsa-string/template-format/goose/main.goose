import std;

// template-format (goose entry) -- hand-written template formatter over
// integer codes: records from xorshift64 seeded with 13579 are substituted
// into the template code array by scanning for '{' (123) ... '}' (125),
// hand-comparing the placeholder name codes to the known key code arrays,
// and appending hand-formatted value codes to an output code array. No
// library string substitution/format function is used anywhere. The
// template, key, record and output code buffers are flat i64 arrays.

const RECORDS: i64 = 20000;
const MOD: i64 = 65521;

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

// Hand-written decimal formatting by divmod: digits via a reversed buffer,
// no leading zeros except 0 itself. Writes into out at out_len, returns
// the new length.
fn append_decimal(out: i64[:], out_len: i64, value: i64) -> i64 {
    var len = out_len;
    if value == 0 {
        out[len] = 48;
        return len + 1;
    }
    var rev: i64[8] = [0, 0, 0, 0, 0, 0, 0, 0];
    var rev_len: i64 = 0;
    var t: i64 = value;
    while t > 0 {
        rev[rev_len] = 48 + (t % 10);
        rev_len = rev_len + 1;
        t = t / 10;
    }
    var k: i64 = rev_len - 1;
    while k >= 0 {
        out[len] = rev[k];
        len = len + 1;
        k = k - 1;
    }
    return len;
}

// Hand comparison of a_len codes in a against b_len codes in b.
fn equal_codes(a: i64[:], a_len: i64, b: i64[:], b_len: i64) -> bool {
    if a_len != b_len {
        return false;
    }
    var i: i64 = 0;
    while i < a_len {
        if a[i] != b[i] {
            return false;
        }
        i = i + 1;
    }
    return true;
}

fn main() {
    // Template codes for:
    // user={name} score={score} ratio={ratio} ok={ok} items={items}
    var template_codes: i64[61] = [
        117, 115, 101, 114, 61, 123, 110, 97, 109, 101, 125, 32,
        115, 99, 111, 114, 101, 61, 123, 115, 99, 111, 114, 101, 125, 32,
        114, 97, 116, 105, 111, 61, 123, 114, 97, 116, 105, 111, 125, 32,
        111, 107, 61, 123, 111, 107, 125, 32,
        105, 116, 101, 109, 115, 61, 123, 105, 116, 101, 109, 115, 125,
    ];
    var key_name: i64[4] = [110, 97, 109, 101];
    var key_score: i64[5] = [115, 99, 111, 114, 101];
    var key_ratio: i64[5] = [114, 97, 116, 105, 111];
    var key_ok: i64[2] = [111, 107];
    var key_items: i64[5] = [105, 116, 101, 109, 115];

    var state: u64 = 13579;
    var total: i64 = 0;
    var out: i64[128] = [
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    ];

    var rec: i64 = 0;
    while rec < RECORDS {
        var name_codes: i64[5] = [0, 0, 0, 0, 0];
        var j: i64 = 0;
        while j < 5 {
            state = xs_next(state);
            name_codes[j] = 97 + ((state % 26) as i64);
            j = j + 1;
        }
        state = xs_next(state);
        let score: i64 = (state % 100000) as i64;
        state = xs_next(state);
        let ratio_thousandths: i64 = (state % 100000) as i64;
        state = xs_next(state);
        let ok: bool = (state % 2) == 0;
        var items: i64[3] = [0, 0, 0];
        j = 0;
        while j < 3 {
            state = xs_next(state);
            items[j] = (state % 1000) as i64;
            j = j + 1;
        }

        var out_len: i64 = 0;
        var ti: i64 = 0;
        while ti < 61 {
            let code: i64 = template_codes[ti];
            if code != 123 {
                out[out_len] = code;
                out_len = out_len + 1;
                ti = ti + 1;
            } else {
                ti = ti + 1; // skip '{'
                var ph: i64[8] = [0, 0, 0, 0, 0, 0, 0, 0];
                var ph_len: i64 = 0;
                while ti < 61 && template_codes[ti] != 125 {
                    ph[ph_len] = template_codes[ti];
                    ph_len = ph_len + 1;
                    ti = ti + 1;
                }
                ti = ti + 1; // skip '}'
                if equal_codes(ph[..], ph_len, key_name[..], 4) {
                    j = 0;
                    while j < 5 {
                        out[out_len] = name_codes[j];
                        out_len = out_len + 1;
                        j = j + 1;
                    }
                } else if equal_codes(ph[..], ph_len, key_score[..], 5) {
                    out_len = append_decimal(out[..], out_len, score);
                } else if equal_codes(ph[..], ph_len, key_ratio[..], 5) {
                    let int_part: i64 = ratio_thousandths / 1000;
                    let frac: i64 = ratio_thousandths % 1000;
                    out_len = append_decimal(out[..], out_len, int_part);
                    out[out_len] = 46;
                    out_len = out_len + 1;
                    out[out_len] = 48 + frac / 100;
                    out_len = out_len + 1;
                    out[out_len] = 48 + (frac / 10) % 10;
                    out_len = out_len + 1;
                    out[out_len] = 48 + frac % 10;
                    out_len = out_len + 1;
                } else if equal_codes(ph[..], ph_len, key_ok[..], 2) {
                    if ok {
                        out[out_len] = 116;
                        out_len = out_len + 1;
                        out[out_len] = 114;
                        out_len = out_len + 1;
                        out[out_len] = 117;
                        out_len = out_len + 1;
                        out[out_len] = 101;
                        out_len = out_len + 1;
                    } else {
                        out[out_len] = 102;
                        out_len = out_len + 1;
                        out[out_len] = 97;
                        out_len = out_len + 1;
                        out[out_len] = 108;
                        out_len = out_len + 1;
                        out[out_len] = 115;
                        out_len = out_len + 1;
                        out[out_len] = 101;
                        out_len = out_len + 1;
                    }
                } else if equal_codes(ph[..], ph_len, key_items[..], 5) {
                    out[out_len] = 91;
                    out_len = out_len + 1;
                    out_len = append_decimal(out[..], out_len, items[0]);
                    out[out_len] = 44;
                    out_len = out_len + 1;
                    out[out_len] = 32;
                    out_len = out_len + 1;
                    out_len = append_decimal(out[..], out_len, items[1]);
                    out[out_len] = 44;
                    out_len = out_len + 1;
                    out[out_len] = 32;
                    out_len = out_len + 1;
                    out_len = append_decimal(out[..], out_len, items[2]);
                    out[out_len] = 93;
                    out_len = out_len + 1;
                }
            }
        }

        total = (total * 31 + out_len) % MOD;
        var i: i64 = 0;
        while i < out_len {
            total = (total * 31 + out[i]) % MOD;
            i = i + 1;
        }
        rec = rec + 1;
    }

    print(RECORDS);
    print(total);
}
