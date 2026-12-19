import std;

struct Elem {
    id: i64,
    parent: i64,
    rank: i64,
}

var pool: Elem[>..] = [];

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

fn find(x0: i64) -> i64 {
    var x = x0;
    while pool[x].parent != x {
        pool[x].parent = pool[pool[x].parent].parent;
        x = pool[x].parent;
    }
    return x;
}

fn unite(a: i64, b: i64) {
    var ra = find(a);
    var rb = find(b);
    if ra == rb { return; }
    if pool[ra].rank < pool[rb].rank {
        let t = ra;
        ra = rb;
        rb = t;
    }
    pool[rb].parent = ra;
    if pool[ra].rank == pool[rb].rank {
        pool[ra].rank += 1;
    }
}

fn main() {
    for i in 200000 {
        let idx: i64 = i;
        pool.push(Elem { id: idx, parent: idx, rank: 0 });
    }

    var r: u64 = 12345;
    for op in 300000 {
        r = xs_next(r);
        let a: i64 = (r % 200000) as i64;
        r = xs_next(r);
        let b: i64 = (r % 200000) as i64;
        unite(a, b);
    }

    var seen: bool[>..] = [];
    for i in 200000 {
        seen.push(false);
    }

    var components: i64 = 0;
    var total: i64 = 0;
    for i in 200000 {
        let root = find(i);
        total = (total * 31 + (pool[root].id + 1)) % 65521;
        if !seen[pool[root].id] {
            seen[pool[root].id] = true;
            components += 1;
        }
    }
    print(components);
    print(total);
}
