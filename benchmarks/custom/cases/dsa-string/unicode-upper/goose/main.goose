import std;

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

fn generate() -> i64[>..] {
    var codes: i64[>..] = [];
    var r: u64 = 777777;
    for i in 200000 {
        r = xs_next(r);
        codes.push((r % 256) as i64);
    }
    return codes;
}

fn upper(c: i64) -> i64 {
    if c >= 97 && c <= 122 {
        return c - 32;
    } else if c >= 224 && c <= 254 && c != 247 {
        return c - 32;
    } else if c == 255 {
        return 255;
    } else {
        return c;
    }
}

fn fold_pass(codes: i64[:], total0: i64) -> i64 {
    var total: i64 = total0;
    var changed: i64 = 0;
    for i in 200000 {
        let c: i64 = codes[i];
        let up: i64 = upper(c);
        if up != c {
            changed += 1;
        }
        total = (total * 31 + up) % 65521;
    }
    total = (total * 31 + changed) % 65521;
    return total;
}

fn main() {
    var codes = generate();
    var total: i64 = 0;
    for pass in 4 {
        total = fold_pass(codes[..], total);
    }
    print(200000);
    print(total);
}
