import std;

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

fn main() {
    var state: u64 = 31337;
    var seq: i64[>..] = [];
    for i in 200000 {
        state = xs_next(state);
        seq.push((state % 4) as i64);
    }

    var counts: i64[>..] = [];
    for i in 4 {
        counts.push(0);
    }

    var total: i64 = 0;
    var pos: i64 = 200000 - 1;
    while pos >= 0 {
        let c: i64 = 3 - seq[pos];
        total = (total * 31 + c) % 65521;
        counts[c] = counts[c] + 1;
        pos -= 1;
    }
    var k: i64 = 0;
    while k < 4 {
        total = (total * 31 + (counts[k] % 65521)) % 65521;
        k += 1;
    }

    print(200000);
    print(total);
}
