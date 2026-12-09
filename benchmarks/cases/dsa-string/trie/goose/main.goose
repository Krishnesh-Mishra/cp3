import std;

let WORDS = 50000;
let LEN = 8;
let MOD = 65521;

struct Node {
    ch: i64,
    child: i64,
    sibling: i64,
    terminal: bool,
}

var pool: Node[>..] = [];

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

fn find_child(start: i64, code: i64) -> i64 {
    var cur = start;
    while cur != -1 {
        if pool[cur].ch == code {
            return cur;
        }
        cur = pool[cur].sibling;
    }
    return -1;
}

fn append_child(parent: i64, node: i64) {
    if pool[parent].child == -1 {
        pool[parent].child = node;
    } else {
        var cur = pool[parent].child;
        while pool[cur].sibling != -1 {
            cur = pool[cur].sibling;
        }
        pool[cur].sibling = node;
    }
}

fn set_terminal(node: i64) {
    pool[node].terminal = true;
}

fn main() {
    pool.push(Node { ch: -1, child: -1, sibling: -1, terminal: false });
    let root: i64 = 0;
    var node_count: i64 = 0;

    var r: u64 = 12345;
    for w in WORDS {
        var cur = root;
        var final_node = root;
        for p in LEN {
            r = xs_next(r);
            let code: i64 = (r % 26) as i64;
            let found = find_child(pool[cur].child, code);
            if found != -1 {
                cur = found;
            } else {
                pool.push(Node { ch: code, child: -1, sibling: -1, terminal: false });
                let node: i64 = pool.len - 1;
                node_count = node_count + 1;
                append_child(cur, node);
                cur = node;
            }
            final_node = cur;
        }
        set_terminal(final_node);
    }

    var total: i64 = 0;

    r = 12345;
    for w in WORDS {
        var cur = root;
        var alive: bool = true;
        var last_code: i64 = 0;
        for p in LEN {
            r = xs_next(r);
            let code: i64 = (r % 26) as i64;
            last_code = code;
            if alive {
                let found = find_child(pool[cur].child, code);
                if found != -1 {
                    cur = found;
                } else {
                    alive = false;
                }
            }
        }
        let found_word: bool = alive && pool[cur].terminal;
        if found_word {
            total = (total * 31 + 1) % MOD;
        } else {
            total = (total * 31) % MOD;
        }
        total = (total * 31 + last_code) % MOD;
    }

    r = 12345;
    for w in WORDS {
        var cur = root;
        var alive: bool = true;
        var last_code: i64 = 0;
        for p in LEN {
            r = xs_next(r);
            var code: i64 = (r % 26) as i64;
            if p == LEN - 1 {
                code = (code + 1) % 26;
            }
            last_code = code;
            if alive {
                let found = find_child(pool[cur].child, code);
                if found != -1 {
                    cur = found;
                } else {
                    alive = false;
                }
            }
        }
        let found_word: bool = alive && pool[cur].terminal;
        if found_word {
            total = (total * 31 + 1) % MOD;
        } else {
            total = (total * 31) % MOD;
        }
        total = (total * 31 + last_code) % MOD;
    }

    print(node_count);
    print(total);
}
