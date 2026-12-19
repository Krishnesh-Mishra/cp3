import std;

let DEPTH: i64 = 14;
let PASSES: i64 = 4;
let MOD: i64 = 65521;

struct Node {
    value: i64,
    parent: i64,
    left: i64,
    right: i64,
}

var pool: Node[>..] = [];

recursive fn build(depth: i64, parent: i64, idx: i64) -> i64 {
    pool.push(Node {
        value: ((idx * 31 + 7) % 10007) + 1,
        parent: parent,
        left: -1,
        right: -1,
    });
    let me: i64 = pool.len - 1;
    if depth > 0 {
        let left = build(depth - 1, me, idx * 2);
        pool[me].left = left;
        let right = build(depth - 1, me, idx * 2 + 1);
        pool[me].right = right;
    }
    return me;
}

recursive fn visit(n: i64, total: i64) -> i64 {
    var t: i64 = (total * 31 + pool[n].value) % MOD;
    var p = pool[n].parent;
    while p != -1 {
        t = (t * 31 + pool[p].value) % MOD;
        p = pool[p].parent;
    }
    if pool[n].left != -1 {
        t = visit(pool[n].left, t);
    }
    if pool[n].right != -1 {
        t = visit(pool[n].right, t);
    }
    return t;
}

fn main() {
    var root = build(DEPTH, -1, 1);
    var total: i64 = 0;
    for pass in PASSES {
        total = visit(root, total);
    }
    print(32767);
    print(total);
}
