import std;

struct CharIter {
    index: i64,
    arr: i64[>..]&,
}

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

fn char_has_next(it: CharIter&) -> bool {
    return it.index < it.arr.len;
}

fn char_next(it: CharIter&) -> i64 {
    let v = it.arr[it.index];
    it.index += 1;
    return v;
}

fn main() {
    var r: u64 = 97531;
    var codes: i64[>..] = [];
    for i in 1000000 {
        r = xs_next(r);
        codes.push(97 + (r % 26) as i64);
    }

    var total: i64 = 0;
    var vowels: i64 = 0;

    // Style 1: index loop.
    var i: i64 = 0;
    while i < 1000000 {
        let code = codes[i];
        total = (total * 31 + code) % 65521;
        if code == 97 || code == 101 || code == 105 || code == 111 || code == 117 {
            vowels += 1;
        }
        i += 1;
    }
    total = (total * 31 + vowels) % 65521;

    // Style 2: iterator object.
    vowels = 0;
    var char_iter = CharIter { index: 0, arr: codes };
    while char_has_next(char_iter) {
        let code = char_next(char_iter);
        total = (total * 31 + code) % 65521;
        if code == 97 || code == 101 || code == 105 || code == 111 || code == 117 {
            vowels += 1;
        }
    }
    total = (total * 31 + vowels) % 65521;

    // Style 3: reverse index loop.
    vowels = 0;
    var j: i64 = 999999;
    while j >= 0 {
        let code = codes[j];
        total = (total * 31 + code) % 65521;
        if code == 97 || code == 101 || code == 105 || code == 111 || code == 117 {
            vowels += 1;
        }
        j -= 1;
    }
    total = (total * 31 + vowels) % 65521;

    print(1000000);
    print(total);
}
