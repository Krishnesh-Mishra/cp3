import std;

let ITERATIONS = 100000;
let KEY_MOD = 1000000;
let MOD = 65521;

var size: i64 = 0;

struct Node {
    key: i64,
    left: i64,
    right: i64,
}

var pool: Node[>..] = [];

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

recursive fn insert(root: i64, key: i64) -> i64 {
    if root == -1 {
        size = size + 1;
        pool.push(Node { key: key, left: -1, right: -1 });
        return pool.len - 1;
    }
    if key < pool[root].key {
        let l = pool[root].left;
        pool[root].left = insert(l, key);
    } else if key > pool[root].key {
        let r = pool[root].right;
        pool[root].right = insert(r, key);
    }
    return root;
}

// Search returns steps when found and -steps when not found (0 for an
// empty tree); steps counts the nodes visited.
recursive fn search(root: i64, key: i64) -> i64 {
    if root == -1 { return 0; }
    if key == pool[root].key { return 1; }
    var rest: i64 = 0;
    if key < pool[root].key {
        let l = pool[root].left;
        rest = search(l, key);
    } else {
        let r = pool[root].right;
        rest = search(r, key);
    }
    if rest > 0 { return rest + 1; }
    if rest < 0 { return rest - 1; }
    return -1;
}

recursive fn min_key(root: i64) -> i64 {
    let l = pool[root].left;
    if l == -1 { return pool[root].key; }
    return min_key(l);
}

recursive fn delete_node(root: i64, key: i64) -> i64 {
    if root == -1 { return -1; }
    if key < pool[root].key {
        let l = pool[root].left;
        pool[root].left = delete_node(l, key);
        return root;
    }
    if key > pool[root].key {
        let r = pool[root].right;
        pool[root].right = delete_node(r, key);
        return root;
    }
    let l = pool[root].left;
    let r = pool[root].right;
    if l == -1 {
        size = size - 1;
        return r;
    }
    if r == -1 {
        size = size - 1;
        return l;
    }
    let succ = min_key(r);
    pool[root].key = succ;
    pool[root].right = delete_node(r, succ);
    return root;
}

fn main() {
    var root: i64 = -1;
    var r: u64 = 12345;
    for i in ITERATIONS {
        r = xs_next(r);
        let key: i64 = (r % KEY_MOD) as i64;
        root = insert(root, key);
    }

    var total: i64 = 0;
    var found_count2: i64 = 0;
    r = 12345;
    for i in ITERATIONS {
        r = xs_next(r);
        let key: i64 = (r % KEY_MOD) as i64;
        let result = search(root, key);
        var steps = result;
        if steps < 0 { steps = -steps; }
        total = (total * 31 + steps) % MOD;
        if result > 0 {
            total = (total * 31 + key) % MOD;
            found_count2 = found_count2 + 1;
        }
    }

    r = 12345;
    for i in ITERATIONS {
        r = xs_next(r);
        let key: i64 = (r % KEY_MOD) as i64;
        if i % 2 == 0 {
            root = delete_node(root, key);
        }
    }

    r = 12345;
    for i in ITERATIONS {
        r = xs_next(r);
        let key: i64 = (r % KEY_MOD) as i64;
        let result = search(root, key);
        var steps = result;
        if steps < 0 { steps = -steps; }
        total = (total * 31 + steps) % MOD;
        if result > 0 {
            total = (total * 31 + key) % MOD;
        }
    }

    print(size);
    print(total);
}
