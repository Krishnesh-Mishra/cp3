const SEG_LEN: i32 = 250_000;
const MOD: i32 = 65521;

fn xs_next(mut x: u64) -> u64 {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    x
}

fn main() {
    let mut state: u64 = 12345;
    let mut total: i32 = 0;

    // Segment ONE: 250000 random letters, code = next % 26 ('a' + code).
    let mut one: Vec<i32> = Vec::with_capacity(SEG_LEN as usize);
    for _i in 0..SEG_LEN {
        state = xs_next(state);
        one.push((state % 26) as i32);
    }
    let mut count_one: i32 = 0;
    for i in 0..SEG_LEN {
        total = (total * 31 + one[i as usize]) % MOD;
        count_one += 1;
    }

    // Segment THREE: 250000 residues repeating "acgtacgtac"
    // (codes 0, 2, 6, 19, 0, 2, 6, 19, 0, 2); the stream does not advance.
    let pattern: [i32; 10] = [0, 2, 6, 19, 0, 2, 6, 19, 0, 2];
    let mut three: Vec<i32> = Vec::with_capacity(SEG_LEN as usize);
    for i in 0..SEG_LEN {
        three.push(pattern[(i % 10) as usize]);
    }
    let mut count_three: i32 = 0;
    for i in 0..SEG_LEN {
        total = (total * 31 + three[i as usize]) % MOD;
        count_three += 1;
    }

    // Segment TWO: 250000 weighted residues over "acgt" only, drawn from the
    // same stream (weights a=30, c=20, g=20, t=30).
    let mut two: Vec<i32> = Vec::with_capacity(SEG_LEN as usize);
    for _i in 0..SEG_LEN {
        state = xs_next(state);
        let draw = state % 100;
        let code: i32 = if draw < 30 {
            0
        } else if draw < 50 {
            2
        } else if draw < 70 {
            6
        } else {
            19
        };
        two.push(code);
    }
    let mut count_two: i32 = 0;
    for i in 0..SEG_LEN {
        total = (total * 31 + two[i as usize]) % MOD;
        count_two += 1;
    }

    println!("{}\n{}", count_one + count_three + count_two, total);
}
