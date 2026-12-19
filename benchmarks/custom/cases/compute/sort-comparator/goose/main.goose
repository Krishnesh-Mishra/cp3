import std;

// Goose has no storable function values, so the comparator is a named fn
// with the same (a, b) -> bool signature; the global `descending` flag
// selects ascending (false) or descending (true) inside it, and the merge
// still calls `cmp` for every comparison.
var descending: bool = false;

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

fn generate() -> i32[>..] {
    var arr: i32[>..] = [];
    var r: u64 = 12345;
    for i in 200000 {
        r = xs_next(r);
        arr.push((r % 1000000) as i32);
    }
    return arr;
}

fn cmp(a: i32, b: i32) -> bool {
    if descending {
        return a > b;
    }
    return a < b;
}

recursive fn sort_range(arr: i32[:], tmp: i32[:], lo: i64, hi: i64) {
    if hi - lo <= 1 { return; }
    let mid: i64 = (lo + hi) / 2;
    sort_range(arr, tmp, lo, mid);
    sort_range(arr, tmp, mid, hi);
    var i: i64 = lo;
    var j: i64 = mid;
    var k: i64 = lo;
    while i < mid && j < hi {
        if cmp(arr[i], arr[j]) {
            tmp[k] = arr[i];
            i += 1;
        } else {
            tmp[k] = arr[j];
            j += 1;
        }
        k += 1;
    }
    while i < mid {
        tmp[k] = arr[i];
        i += 1;
        k += 1;
    }
    while j < hi {
        tmp[k] = arr[j];
        j += 1;
        k += 1;
    }
    var p: i64 = lo;
    while p < hi {
        arr[p] = tmp[p];
        p += 1;
    }
}

fn sort_with_comparator(arr: i32[:]) {
    var tmp: i32[>..] = [];
    for i in 200000 {
        tmp.push(0);
    }
    sort_range(arr, tmp[..], 0, 200000);
}

fn fold(arr: i32[:], total0: i32) -> i32 {
    var total: i32 = total0;
    for i in 200000 {
        total = (total * 31 + arr[i]) % 65521;
    }
    return total;
}

fn main() {
    var total: i32 = 0;
    descending = false;
    var arr = generate();
    sort_with_comparator(arr[..]);
    total = fold(arr[..], total);
    descending = true;
    arr = generate();
    sort_with_comparator(arr[..]);
    total = fold(arr[..], total);
    print(200000);
    print(total);
}
