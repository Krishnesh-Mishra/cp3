// iterators-generators (goose entry) -- three hand-written iterator states
// consumed by explicit while loops calling has_next/next functions: an
// array iterator, a Fibonacci generator-style iterator, and a range
// iterator. Same workload, protocol and output as every other entry
// (expected lines in the README).
//
// Goose has no classes or methods, so the iterator state lives in plain
// structs and the protocol functions take a reference (T&) to the state.
// Goose also requires a resizable field to be a struct's final field, so
// ArrayIter declares arr last (index, limit, arr); the fields and the
// next/has_next logic are otherwise the same as every other entry.

import std;

struct ArrayIter {
    index: i64,
    limit: i64,
    arr: i64[>..]&,
}

struct FibIter {
    a: i64,
    b: i64,
    left: i64,
}

struct RangeIter {
    cur: i64,
    step: i64,
    end: i64,
}

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

fn array_has_next(it: ArrayIter&) -> bool {
    return it.index < it.limit;
}

fn array_next(it: ArrayIter&) -> i64 {
    let v = it.arr[it.index];
    it.index += 1;
    return v;
}

fn fib_has_next(it: FibIter&) -> bool {
    return it.left > 0;
}

fn fib_next(it: FibIter&) -> i64 {
    let v = it.a;
    let na = it.b;
    let nb = (it.a + it.b) % 1000003;
    it.a = na;
    it.b = nb;
    it.left -= 1;
    return v;
}

fn range_has_next(it: RangeIter&) -> bool {
    return it.cur < it.end;
}

fn range_next(it: RangeIter&) -> i64 {
    let v = it.cur;
    it.cur += it.step;
    return v;
}

fn main() {
    var r: u64 = 12345;
    var arr: i64[>..] = [];
    for i in 500000 {
        r = xs_next(r);
        arr.push((r % 100000) as i64);
    }

    var consumed: i64 = 0;
    var total: i64 = 0;

    var array_iter = ArrayIter { index: 0, limit: 500000, arr: arr };
    while array_has_next(array_iter) {
        let v = array_next(array_iter);
        consumed += 1;
        total = (total * 31 + (v % 65521)) % 65521;
    }

    var fib_iter = FibIter { a: 0, b: 1, left: 100000 };
    while fib_has_next(fib_iter) {
        let v = fib_next(fib_iter);
        consumed += 1;
        total = (total * 31 + (v % 65521)) % 65521;
    }

    var range_iter = RangeIter { cur: 0, step: 7, end: 1000000 };
    while range_has_next(range_iter) {
        let v = range_next(range_iter);
        consumed += 1;
        total = (total * 31 + (v % 65521)) % 65521;
    }

    print(consumed);
    print(total);
}
