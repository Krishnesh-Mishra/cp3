// hash-string-int (goose entry) -- one hand-written open-addressing table
// (parallel arrays, linear probing) exercised with integer keys, then reset
// and exercised with string keys. No standard-library hash table is used.
//
// The other entries store each string key as an 8-character string in a
// strArr parallel array. A Goose string is a byte slice into a longer-lived
// buffer and a slice of a short-lived buffer does not outlive its
// destination, so this entry stores the string's 8 codes (0..25, in a flat
// codeArr parallel array, slot i at codeArr[i*8 .. i*8+8]) instead -- the
// exact code sequence the other entries hash and compare. See README.
//
// Expected output: 181169 then 34992.
import std;

var used: u8[>..] = [];
var keyInt: i64[>..] = [];
var keyHash: u64[>..] = [];
var vals: i64[>..] = [];
var codeArr: u8[>..] = [];

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

fn hash_int(key: u64) -> u64 {
    var z: u64 = key + 11400714819323198485;
    z = (z ^ (z >> 30)) * 13787848793156543929;
    z = (z ^ (z >> 27)) * 10723151780598845931;
    return z ^ (z >> 31);
}

fn hash_string(codes: u8[8]) -> u64 {
    var h: u64 = 14695981039346656037;
    for j in 8 {
        h = (h ^ codes[j]) * 1099511628211;
    }
    return h;
}

fn put_int(key: i64, value: i64) -> i64 {
    let h = hash_int(key as u64);
    var idx: i64 = (h & 524287) as i64;
    while used[idx] != 0 {
        if keyHash[idx] == h && keyInt[idx] == key {
            vals[idx] = value;
            return 0;
        }
        idx = (idx + 1) & 524287;
    }
    used[idx] = 1;
    keyInt[idx] = key;
    keyHash[idx] = h;
    vals[idx] = value;
    return 1;
}

fn get_int(key: i64) -> i64 {
    let h = hash_int(key as u64);
    var idx: i64 = (h & 524287) as i64;
    while used[idx] != 0 {
        if keyHash[idx] == h && keyInt[idx] == key {
            return vals[idx];
        }
        idx = (idx + 1) & 524287;
    }
    return -1;
}

fn codes_equal(idx: i64, codes: u8[8]) -> bool {
    for j in 8 {
        if codeArr[idx * 8 + j] != codes[j] {
            return false;
        }
    }
    return true;
}

fn put_string(codes: u8[8], h: u64, value: i64) -> i64 {
    var idx: i64 = (h & 524287) as i64;
    while used[idx] != 0 {
        if keyHash[idx] == h && codes_equal(idx, codes) {
            vals[idx] = value;
            return 0;
        }
        idx = (idx + 1) & 524287;
    }
    used[idx] = 1;
    keyHash[idx] = h;
    vals[idx] = value;
    for j in 8 {
        codeArr[idx * 8 + j] = codes[j];
    }
    return 1;
}

fn get_string(codes: u8[8], h: u64) -> i64 {
    var idx: i64 = (h & 524287) as i64;
    while used[idx] != 0 {
        if keyHash[idx] == h && codes_equal(idx, codes) {
            return vals[idx];
        }
        idx = (idx + 1) & 524287;
    }
    return -1;
}

fn main() {
    for i in 524288 {
        used.push(0);
        keyInt.push(0);
        keyHash.push(0);
        vals.push(0);
        for j in 8 {
            codeArr.push(0);
        }
    }

    var r: u64 = 12345;
    var distinctInt: i64 = 0;
    var total: i64 = 0;
    for i in 200000 {
        r = xs_next(r);
        let key: i64 = (r % 1000000) as i64;
        distinctInt += put_int(key, key * 3 + 1);
    }
    r = 12345;
    for i in 200000 {
        r = xs_next(r);
        let key: i64 = (r % 1000000) as i64;
        let found = get_int(key);
        var fv: i64 = found;
        if fv < 0 {
            fv = 0;
        }
        total = (total * 31 + (fv % 65521)) % 65521;
    }
    total = (total * 31 + distinctInt) % 65521;

    for i in 524288 {
        used[i] = 0;
    }
    var distinctString: i64 = 0;
    var codes: u8[8] = [0, 0, 0, 0, 0, 0, 0, 0];
    r = 12345;
    for i in 100000 {
        var first: i64 = 0;
        var last: i64 = 0;
        for j in 8 {
            r = xs_next(r);
            let c: u8 = (r % 26) as u8;
            codes[j] = c;
            if j == 0 {
                first = c;
            }
            if j == 7 {
                last = c;
            }
        }
        distinctString += put_string(codes, hash_string(codes), first * 100 + last);
    }
    r = 12345;
    for i in 100000 {
        for j in 8 {
            r = xs_next(r);
            codes[j] = (r % 26) as u8;
        }
        let found = get_string(codes, hash_string(codes));
        var fv: i64 = found;
        if fv < 0 {
            fv = 0;
        }
        total = (total * 31 + (fv % 65521)) % 65521;
    }
    total = (total * 31 + distinctString) % 65521;

    print(distinctInt);
    print(total);
}
