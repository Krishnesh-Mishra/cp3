import std;

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

fn norm(v: i64) -> i64 {
    return ((v % 65521) + 65521) % 65521;
}

// Hand-written parse of the integer part only: optional '-' (45), then
// digits (48..57) until '.' (46). No library conversion is used.
fn parse_int_hand(codes: i64[:]) -> i64 {
    var idx: i64 = 0;
    var sign: i64 = 1;
    if codes[idx] == 45 {
        sign = -1;
        idx = idx + 1;
    }
    var v: i64 = 0;
    while idx < codes.len && codes[idx] != 46 {
        v = v * 10 + (codes[idx] - 48);
        idx = idx + 1;
    }
    return sign * v;
}

// Hand-written parse in integer thousandths: sign * (intPart * 1000 + frac),
// where the exactly three fractional digits form frac (e.g. 007 -> 7).
fn parse_thousandths_hand(codes: i64[:]) -> i64 {
    var idx: i64 = 0;
    var sign: i64 = 1;
    if codes[idx] == 45 {
        sign = -1;
        idx = idx + 1;
    }
    var int_part: i64 = 0;
    while idx < codes.len && codes[idx] != 46 {
        int_part = int_part * 10 + (codes[idx] - 48);
        idx = idx + 1;
    }
    idx = idx + 1;
    var frac: i64 = 0;
    while idx < codes.len {
        frac = frac * 10 + (codes[idx] - 48);
        idx = idx + 1;
    }
    return sign * (int_part * 1000 + frac);
}

// Hand-written format of a thousandths value back to codes by divmod:
// optional '-', integer digits via a reversed buffer, '.', then three
// zero-padded fractional digits. Writes into buf, returns its length.
fn format_back(v: i64, buf: i64[:]) -> i64 {
    var len: i64 = 0;
    var neg: bool = v < 0;
    var mag: i64 = v;
    if neg {
        mag = -v;
    }
    if neg {
        buf[len] = 45;
        len = len + 1;
    }
    let int_part: i64 = mag / 1000;
    let frac_part: i64 = mag % 1000;
    if int_part == 0 {
        buf[len] = 48;
        len = len + 1;
    } else {
        var rev: i64[8] = [0, 0, 0, 0, 0, 0, 0, 0];
        var rev_len: i64 = 0;
        var t: i64 = int_part;
        while t > 0 {
            rev[rev_len] = 48 + (t % 10);
            rev_len = rev_len + 1;
            t = t / 10;
        }
        var k: i64 = rev_len - 1;
        while k >= 0 {
            buf[len] = rev[k];
            len = len + 1;
            k = k - 1;
        }
    }
    buf[len] = 46;
    len = len + 1;
    buf[len] = 48 + frac_part / 100;
    len = len + 1;
    buf[len] = 48 + (frac_part / 10) % 10;
    len = len + 1;
    buf[len] = 48 + frac_part % 10;
    len = len + 1;
    return len;
}

fn main() {
    // Goose has no nested dynamic code arrays in this entry's shape, so all
    // codes live in one flat array with a start offset and length per entry;
    // each entry is passed to the hand functions above as a slice.
    var all_codes: i64[>..] = [];
    var offsets: i64[>..] = [];
    var lens: i64[>..] = [];
    var r: u64 = 1357;
    for i in 200000 {
        r = xs_next(r);
        var neg: bool = (r % 4) == 0;
        r = xs_next(r);
        var int_part: i64 = (r % 100000) as i64;
        r = xs_next(r);
        var frac_part: i64 = (r % 1000) as i64;
        let start: i64 = all_codes.len;
        offsets.push(start);
        if neg {
            all_codes.push(45);
        }
        if int_part == 0 {
            all_codes.push(48);
        } else {
            var rev: i64[8] = [0, 0, 0, 0, 0, 0, 0, 0];
            var rev_len: i64 = 0;
            var t: i64 = int_part;
            while t > 0 {
                rev[rev_len] = 48 + (t % 10);
                rev_len = rev_len + 1;
                t = t / 10;
            }
            var k: i64 = rev_len - 1;
            while k >= 0 {
                all_codes.push(rev[k]);
                k = k - 1;
            }
        }
        all_codes.push(46);
        all_codes.push(48 + frac_part / 100);
        all_codes.push(48 + (frac_part / 10) % 10);
        all_codes.push(48 + frac_part % 10);
        lens.push(all_codes.len - start);
    }

    var total: i64 = 0;
    var fmt_buf: i64[16] = [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0];
    for i in 200000 {
        let codes = all_codes[offsets[i]..offsets[i] + lens[i]];
        let vi: i64 = parse_int_hand(codes);
        total = (total * 31 + norm(vi)) % 65521;
        let vt: i64 = parse_thousandths_hand(codes);
        total = (total * 31 + norm(vt)) % 65521;
        let flen: i64 = format_back(vt, fmt_buf[..]);
        var k: i64 = 0;
        while k < flen {
            total = (total * 31 + fmt_buf[k]) % 65521;
            k = k + 1;
        }
    }
    print(200000);
    print(total);
}
