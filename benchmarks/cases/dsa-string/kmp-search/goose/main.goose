import std;

const LEN: i64 = 500000;
const PATLEN: i64 = 16;
const MOD: i64 = 65521;

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

fn main() {
    var r: u64 = 86420;
    var text: i64[>..] = [];
    for i in LEN {
        r = xs_next(r);
        text.push((r % 4) as i64);
    }

    var pattern: i64[>..] = [];
    for p in PATLEN {
        r = xs_next(r);
        pattern.push((r % 4) as i64);
    }

    var plants: i64[>..] = [];
    plants.push(1000);
    plants.push(100000);
    plants.push(250000);
    plants.push(499000);
    for pos in plants {
        for k in PATLEN {
            text[pos + k] = pattern[k];
        }
    }

    var pi: i64[>..] = [];
    for z in PATLEN {
        pi.push(0);
    }
    var pk: i64 = 0;
    var i: i64 = 1;
    while i < PATLEN {
        while pk > 0 && pattern[pk] != pattern[i] {
            pk = pi[pk - 1];
        }
        if pattern[pk] == pattern[i] {
            pk = pk + 1;
        }
        pi[i] = pk;
        i = i + 1;
    }

    var total: i64 = 0;
    for f in PATLEN {
        total = (total * 31 + pi[f]) % MOD;
    }

    var count: i64 = 0;
    var j: i64 = 0;
    for i in LEN {
        while j > 0 && text[i] != pattern[j] {
            j = pi[j - 1];
        }
        if text[i] == pattern[j] {
            j = j + 1;
        }
        if j == PATLEN {
            count = count + 1;
            total = (total * 31 + ((i - PATLEN + 1) % MOD)) % MOD;
            j = pi[j - 1];
        }
    }
    total = (total * 31 + count) % MOD;

    print(count);
    print(total);
}
