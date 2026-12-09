const COUNT: i32 = 200_000;
const MOD: i32 = 65521;

fn xs_next(x: u64) -> u64 {
    let mut y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    y
}

fn norm(v: i32) -> i32 {
    ((v % MOD) + MOD) % MOD
}

// Hand-written parse of the integer part only: optional '-' (45), then
// digits (48..57) until '.' (46). No library conversion is used.
fn parse_int_hand(codes: &[i32]) -> i32 {
    let mut idx: i32 = 0;
    let mut sign: i32 = 1;
    if codes[idx as usize] == 45 {
        sign = -1;
        idx += 1;
    }
    let mut v: i32 = 0;
    while idx < codes.len() as i32 && codes[idx as usize] != 46 {
        v = v * 10 + (codes[idx as usize] - 48);
        idx += 1;
    }
    sign * v
}

// Hand-written parse in integer thousandths: sign * (intPart * 1000 + frac),
// where the exactly three fractional digits form frac (e.g. 007 -> 7).
fn parse_thousandths_hand(codes: &[i32]) -> i32 {
    let mut idx: i32 = 0;
    let mut sign: i32 = 1;
    if codes[idx as usize] == 45 {
        sign = -1;
        idx += 1;
    }
    let mut int_part: i32 = 0;
    while idx < codes.len() as i32 && codes[idx as usize] != 46 {
        int_part = int_part * 10 + (codes[idx as usize] - 48);
        idx += 1;
    }
    idx += 1; // skip '.'
    let mut frac: i32 = 0;
    while idx < codes.len() as i32 {
        frac = frac * 10 + (codes[idx as usize] - 48);
        idx += 1;
    }
    sign * (int_part * 1000 + frac)
}

// Hand-written format of a thousandths value back to codes by divmod:
// optional '-', integer digits via a reversed buffer, '.', then three
// zero-padded fractional digits. Writes into buf, returns its length.
fn format_back(v: i32, buf: &mut [i32]) -> i32 {
    let mut len: i32 = 0;
    let neg = v < 0;
    let mut mag = v;
    if neg {
        mag = -v;
    }
    if neg {
        buf[len as usize] = 45;
        len += 1;
    }
    let int_part = mag / 1000;
    let frac_part = mag % 1000;
    if int_part == 0 {
        buf[len as usize] = 48;
        len += 1;
    } else {
        let mut rev = [0i32; 8];
        let mut rev_len: i32 = 0;
        let mut t = int_part;
        while t > 0 {
            rev[rev_len as usize] = 48 + (t % 10);
            rev_len += 1;
            t /= 10;
        }
        let mut k = rev_len - 1;
        while k >= 0 {
            buf[len as usize] = rev[k as usize];
            len += 1;
            k -= 1;
        }
    }
    buf[len as usize] = 46;
    len += 1;
    buf[len as usize] = 48 + frac_part / 100;
    len += 1;
    buf[len as usize] = 48 + (frac_part / 10) % 10;
    len += 1;
    buf[len as usize] = 48 + frac_part % 10;
    len += 1;
    len
}

fn main() {
    let mut entries: Vec<Vec<i32>> = Vec::with_capacity(COUNT as usize);
    let mut r: u64 = 1357;
    for _i in 0..COUNT {
        r = xs_next(r);
        let neg = (r % 4) == 0;
        r = xs_next(r);
        let int_part = (r % 100_000) as i32;
        r = xs_next(r);
        let frac_part = (r % 1000) as i32;
        let mut codes: Vec<i32> = Vec::with_capacity(10);
        if neg {
            codes.push(45);
        }
        if int_part == 0 {
            codes.push(48);
        } else {
            let mut rev = [0i32; 8];
            let mut rev_len: i32 = 0;
            let mut t = int_part;
            while t > 0 {
                rev[rev_len as usize] = 48 + (t % 10);
                rev_len += 1;
                t /= 10;
            }
            let mut k = rev_len - 1;
            while k >= 0 {
                codes.push(rev[k as usize]);
                k -= 1;
            }
        }
        codes.push(46);
        codes.push(48 + frac_part / 100);
        codes.push(48 + (frac_part / 10) % 10);
        codes.push(48 + frac_part % 10);
        entries.push(codes);
    }

    let mut total: i32 = 0;
    let mut fmt_buf = [0i32; 16];
    for codes in entries.iter() {
        let vi = parse_int_hand(codes);
        total = (total * 31 + norm(vi)) % MOD;
        let vt = parse_thousandths_hand(codes);
        total = (total * 31 + norm(vt)) % MOD;
        let flen = format_back(vt, &mut fmt_buf);
        let mut k: i32 = 0;
        while k < flen {
            total = (total * 31 + fmt_buf[k as usize]) % MOD;
            k += 1;
        }
    }
    println!("{COUNT}\n{total}");
}
