import std;

const SEG_LEN: i64 = 250000;
const MOD: i64 = 65521;

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

fn main() {
    var state: u64 = 12345;
    var total: i64 = 0;

    // Segment ONE: 250000 random letters, code = next % 26 ('a' + code).
    var one: i64[>..] = [];
    for i in SEG_LEN {
        state = xs_next(state);
        one.push((state % 26) as i64);
    }
    var count_one: i64 = 0;
    var k: i64 = 0;
    while k < SEG_LEN {
        total = (total * 31 + one[k]) % MOD;
        count_one += 1;
        k += 1;
    }

    // Segment THREE: 250000 residues repeating "acgtacgtac"
    // (codes 0, 2, 6, 19, 0, 2, 6, 19, 0, 2); the stream does not advance.
    var pattern: i64[10] = [0, 2, 6, 19, 0, 2, 6, 19, 0, 2];
    var three: i64[>..] = [];
    for i in SEG_LEN {
        three.push(pattern[i % 10]);
    }
    var count_three: i64 = 0;
    k = 0;
    while k < SEG_LEN {
        total = (total * 31 + three[k]) % MOD;
        count_three += 1;
        k += 1;
    }

    // Segment TWO: 250000 weighted residues over "acgt" only, drawn from the
    // same stream (weights a=30, c=20, g=20, t=30).
    var two: i64[>..] = [];
    for i in SEG_LEN {
        state = xs_next(state);
        let draw: i64 = (state % 100) as i64;
        var code: i64 = 0;
        if draw < 30 {
            code = 0;
        } else if draw < 50 {
            code = 2;
        } else if draw < 70 {
            code = 6;
        } else {
            code = 19;
        }
        two.push(code);
    }
    var count_two: i64 = 0;
    k = 0;
    while k < SEG_LEN {
        total = (total * 31 + two[k]) % MOD;
        count_two += 1;
        k += 1;
    }

    print(count_one + count_three + count_two);
    print(total);
}
