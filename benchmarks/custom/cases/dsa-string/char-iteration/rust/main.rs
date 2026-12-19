const LEN: i64 = 1_000_000;
const MOD: i64 = 65521;

fn xs_next(mut x: u64) -> u64 {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    x
}

struct CharIter<'a> {
    arr: &'a [i64],
    index: i64,
}

impl CharIter<'_> {
    fn has_next(&self) -> bool {
        self.index < self.arr.len() as i64
    }

    fn next(&mut self) -> i64 {
        let v = self.arr[self.index as usize];
        self.index += 1;
        v
    }
}

fn main() {
    let mut r: u64 = 97531;
    let mut codes: Vec<i64> = Vec::with_capacity(LEN as usize);
    for _i in 0..LEN {
        r = xs_next(r);
        codes.push(97 + (r % 26) as i64);
    }

    let mut total: i64 = 0;
    let mut vowels: i64 = 0;

    // Style 1: index loop.
    for i in 0..LEN {
        let code = codes[i as usize];
        total = (total * 31 + code) % MOD;
        if code == 97 || code == 101 || code == 105 || code == 111 || code == 117 {
            vowels += 1;
        }
    }
    total = (total * 31 + vowels) % MOD;

    // Style 2: iterator object.
    vowels = 0;
    let mut char_iter = CharIter { arr: &codes, index: 0 };
    while char_iter.has_next() {
        let code = char_iter.next();
        total = (total * 31 + code) % MOD;
        if code == 97 || code == 101 || code == 105 || code == 111 || code == 117 {
            vowels += 1;
        }
    }
    total = (total * 31 + vowels) % MOD;

    // Style 3: reverse index loop.
    vowels = 0;
    let mut i: i64 = LEN - 1;
    while i >= 0 {
        let code = codes[i as usize];
        total = (total * 31 + code) % MOD;
        if code == 97 || code == 101 || code == 105 || code == 111 || code == 117 {
            vowels += 1;
        }
        i -= 1;
    }
    total = (total * 31 + vowels) % MOD;

    println!("{LEN}\n{total}");
}
