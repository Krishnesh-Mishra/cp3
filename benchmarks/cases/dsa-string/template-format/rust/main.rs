// template-format (rust entry) -- hand-written template formatter over
// integer codes: records from xorshift64 seeded with 13579 are substituted
// into the template code array by scanning for '{' (123) ... '}' (125),
// hand-comparing the placeholder name codes to the known key code arrays,
// and appending hand-formatted value codes to an output code array. No
// library string substitution/format function is used anywhere.
//
// Build:  rustc -C opt-level=3 -o template-format.exe main.rs
// Run:    template-format.exe

const RECORDS: i64 = 20000;
const MOD: i64 = 65521;

// Template codes for:
// user={name} score={score} ratio={ratio} ok={ok} items={items}
const TEMPLATE: [i64; 61] = [
    117, 115, 101, 114, 61, 123, 110, 97, 109, 101, 125, 32,
    115, 99, 111, 114, 101, 61, 123, 115, 99, 111, 114, 101, 125, 32,
    114, 97, 116, 105, 111, 61, 123, 114, 97, 116, 105, 111, 125, 32,
    111, 107, 61, 123, 111, 107, 125, 32,
    105, 116, 101, 109, 115, 61, 123, 105, 116, 101, 109, 115, 125,
];
const KEY_NAME: [i64; 4] = [110, 97, 109, 101];
const KEY_SCORE: [i64; 5] = [115, 99, 111, 114, 101];
const KEY_RATIO: [i64; 5] = [114, 97, 116, 105, 111];
const KEY_OK: [i64; 2] = [111, 107];
const KEY_ITEMS: [i64; 5] = [105, 116, 101, 109, 115];

fn xs_next(x: u64) -> u64 {
    let mut y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    y
}

// Hand-written decimal formatting by divmod: digits via a reversed buffer,
// no leading zeros except 0 itself. Writes into out at out_len, returns
// the new length.
fn append_decimal(out: &mut [i64], mut out_len: i64, value: i64) -> i64 {
    if value == 0 {
        out[out_len as usize] = 48;
        return out_len + 1;
    }
    let mut rev = [0i64; 8];
    let mut rev_len: i64 = 0;
    let mut t = value;
    while t > 0 {
        rev[rev_len as usize] = 48 + (t % 10);
        rev_len += 1;
        t /= 10;
    }
    let mut k = rev_len - 1;
    while k >= 0 {
        out[out_len as usize] = rev[k as usize];
        out_len += 1;
        k -= 1;
    }
    out_len
}

// Hand comparison of a_len codes in a against b_len codes in b.
fn equal_codes(a: &[i64], a_len: i64, b: &[i64], b_len: i64) -> bool {
    if a_len != b_len {
        return false;
    }
    let mut i: i64 = 0;
    while i < a_len {
        if a[i as usize] != b[i as usize] {
            return false;
        }
        i += 1;
    }
    true
}

fn main() {
    let mut state: u64 = 13579;
    let mut total: i64 = 0;
    let mut out = [0i64; 128];
    for _rec in 0..RECORDS {
        let mut name_codes = [0i64; 5];
        for j in 0..5 {
            state = xs_next(state);
            name_codes[j] = 97 + (state % 26) as i64;
        }
        state = xs_next(state);
        let score: i64 = (state % 100000) as i64;
        state = xs_next(state);
        let ratio_thousandths: i64 = (state % 100000) as i64;
        state = xs_next(state);
        let ok = (state % 2) == 0;
        let mut items = [0i64; 3];
        for j in 0..3 {
            state = xs_next(state);
            items[j] = (state % 1000) as i64;
        }

        let mut out_len: i64 = 0;
        let template_len = TEMPLATE.len() as i64;
        let mut ti: i64 = 0;
        while ti < template_len {
            let code = TEMPLATE[ti as usize];
            if code != 123 {
                out[out_len as usize] = code;
                out_len += 1;
                ti += 1;
            } else {
                ti += 1; // skip '{'
                let mut ph = [0i64; 8];
                let mut ph_len: i64 = 0;
                while ti < template_len && TEMPLATE[ti as usize] != 125 {
                    ph[ph_len as usize] = TEMPLATE[ti as usize];
                    ph_len += 1;
                    ti += 1;
                }
                ti += 1; // skip '}'
                if equal_codes(&ph, ph_len, &KEY_NAME, 4) {
                    let mut j: i64 = 0;
                    while j < 5 {
                        out[out_len as usize] = name_codes[j as usize];
                        out_len += 1;
                        j += 1;
                    }
                } else if equal_codes(&ph, ph_len, &KEY_SCORE, 5) {
                    out_len = append_decimal(&mut out, out_len, score);
                } else if equal_codes(&ph, ph_len, &KEY_RATIO, 5) {
                    let int_part = ratio_thousandths / 1000;
                    let frac = ratio_thousandths % 1000;
                    out_len = append_decimal(&mut out, out_len, int_part);
                    out[out_len as usize] = 46;
                    out_len += 1;
                    out[out_len as usize] = 48 + frac / 100;
                    out_len += 1;
                    out[out_len as usize] = 48 + (frac / 10) % 10;
                    out_len += 1;
                    out[out_len as usize] = 48 + frac % 10;
                    out_len += 1;
                } else if equal_codes(&ph, ph_len, &KEY_OK, 2) {
                    if ok {
                        out[out_len as usize] = 116;
                        out_len += 1;
                        out[out_len as usize] = 114;
                        out_len += 1;
                        out[out_len as usize] = 117;
                        out_len += 1;
                        out[out_len as usize] = 101;
                        out_len += 1;
                    } else {
                        out[out_len as usize] = 102;
                        out_len += 1;
                        out[out_len as usize] = 97;
                        out_len += 1;
                        out[out_len as usize] = 108;
                        out_len += 1;
                        out[out_len as usize] = 115;
                        out_len += 1;
                        out[out_len as usize] = 101;
                        out_len += 1;
                    }
                } else if equal_codes(&ph, ph_len, &KEY_ITEMS, 5) {
                    out[out_len as usize] = 91;
                    out_len += 1;
                    out_len = append_decimal(&mut out, out_len, items[0]);
                    out[out_len as usize] = 44;
                    out_len += 1;
                    out[out_len as usize] = 32;
                    out_len += 1;
                    out_len = append_decimal(&mut out, out_len, items[1]);
                    out[out_len as usize] = 44;
                    out_len += 1;
                    out[out_len as usize] = 32;
                    out_len += 1;
                    out_len = append_decimal(&mut out, out_len, items[2]);
                    out[out_len as usize] = 93;
                    out_len += 1;
                }
            }
        }

        total = (total * 31 + out_len) % MOD;
        let mut i: i64 = 0;
        while i < out_len {
            total = (total * 31 + out[i as usize]) % MOD;
            i += 1;
        }
    }

    println!("{RECORDS}\n{total}");
}
