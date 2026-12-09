// iterators-generators (rust entry) -- three hand-written iterator objects
// consumed by explicit while (has_next()) loops: an array iterator, a
// Fibonacci generator-style iterator, and a range iterator. Same workload,
// protocol and output as every other entry (expected lines in the README).
// No Iterator trait adapters are used for the measured phases.
//
// Build:  rustc -C opt-level=3 --target x86_64-pc-windows-gnu -o iterators-generators.exe main.rs
// Run:    iterators-generators.exe

const N: i64 = 500_000;
const FIB_COUNT: i64 = 100_000;
const RANGE_STEP: i64 = 7;
const RANGE_END: i64 = 1_000_000;
const MOD: i64 = 65521;
const FIB_MOD: i64 = 1000003;

fn xs_next(mut x: u64) -> u64 {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    x
}

struct ArrayIter<'a> {
    arr: &'a [i64],
    index: i64,
    limit: i64,
}

impl ArrayIter<'_> {
    fn has_next(&self) -> bool {
        self.index < self.limit
    }

    fn next(&mut self) -> i64 {
        let v = self.arr[self.index as usize];
        self.index += 1;
        v
    }
}

struct FibIter {
    a: i64,
    b: i64,
    left: i64,
}

impl FibIter {
    fn has_next(&self) -> bool {
        self.left > 0
    }

    fn next(&mut self) -> i64 {
        let v = self.a;
        let na = self.b;
        let nb = (self.a + self.b) % FIB_MOD;
        self.a = na;
        self.b = nb;
        self.left -= 1;
        v
    }
}

struct RangeIter {
    cur: i64,
    step: i64,
    end: i64,
}

impl RangeIter {
    fn has_next(&self) -> bool {
        self.cur < self.end
    }

    fn next(&mut self) -> i64 {
        let v = self.cur;
        self.cur += self.step;
        v
    }
}

fn main() {
    let mut r: u64 = 12345;
    let mut arr: Vec<i64> = Vec::with_capacity(N as usize);
    for _i in 0..N {
        r = xs_next(r);
        arr.push((r % 100000) as i64);
    }

    let mut consumed: i64 = 0;
    let mut total: i64 = 0;

    let mut array_iter = ArrayIter { arr: &arr, index: 0, limit: N };
    while array_iter.has_next() {
        let v = array_iter.next();
        consumed += 1;
        total = (total * 31 + (v % MOD)) % MOD;
    }

    let mut fib_iter = FibIter { a: 0, b: 1, left: FIB_COUNT };
    while fib_iter.has_next() {
        let v = fib_iter.next();
        consumed += 1;
        total = (total * 31 + (v % MOD)) % MOD;
    }

    let mut range_iter = RangeIter { cur: 0, step: RANGE_STEP, end: RANGE_END };
    while range_iter.has_next() {
        let v = range_iter.next();
        consumed += 1;
        total = (total * 31 + (v % MOD)) % MOD;
    }

    println!("{consumed}\n{total}");
}
