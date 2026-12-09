import std;

const N: i64 = 1000000;
const PASSES: i64 = 4;
const MOD: i64 = 65521;

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

// Goose has no storable function values, so the callbacks are the named
// fns below, bound compile-time to the generic F parameter of each helper.
fn map_fn(x: i64) -> i64 {
    return x * 3 + 1;
}

fn keep_fn(x: i64) -> bool {
    return (x % 7) < 3;
}

fn reduce_fn(acc: i64, x: i64) -> i64 {
    return (acc * 31 + x) % MOD;
}

fn map_arr<F>(arr: i64[:]) -> i64[>..] {
    var out: i64[>..] = [];
    for x in arr {
        out.push(F(x));
    }
    return out;
}

fn filter_arr<F>(arr: i64[:]) -> i64[>..] {
    var out: i64[>..] = [];
    for x in arr {
        if F(x) {
            out.push(x);
        }
    }
    return out;
}

fn reduce_arr<F>(arr: i64[:], init: i64) -> i64 {
    var acc: i64 = init;
    for x in arr {
        acc = F(acc, x);
    }
    return acc;
}

fn main() {
    var base: i64[>..] = [];
    var r: u64 = 12345;
    for i in N {
        r = xs_next(r);
        base.push((r % 1000) as i64);
    }

    var total: i64 = 0;
    for pass in PASSES {
        var mapped = map_arr(base[..], map_fn);
        var filtered = filter_arr(mapped[..], keep_fn);
        var reduced = reduce_arr(filtered[..], 0, reduce_fn);
        total = (total * 31 + reduced) % MOD;
    }
    print(N);
    print(total);
}
