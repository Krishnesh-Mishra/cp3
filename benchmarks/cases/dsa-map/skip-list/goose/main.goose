import std;

struct Node {
    key: i64,
    forward: i64[..12],
}

var pool: Node[>..] = [];
var head: i64 = 0;
var size: i64 = 0;
var total: i64 = 0;
var update: i64[12] = [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0];

fn level_of(key: i64) -> i64 {
    var z: u64 = (key + 1) as u64;
    z = (z * 2654435761) % 4294967296;
    var level: i64 = 1;
    while z >= 2147483648 && level < 12 {
        level += 1;
        z = (z << 1) % 4294967296;
    }
    return level;
}

fn descent(key: i64) {
    var cur = head;
    var lvl: i64 = 11;
    while lvl >= 0 {
        while true {
            let nxt = pool[cur].forward[lvl];
            if nxt == -1 { break; }
            if pool[nxt].key >= key { break; }
            cur = nxt;
        }
        update[lvl] = cur;
        lvl -= 1;
    }
}

fn insert(key: i64) {
    descent(key);
    let lev = level_of(key);
    pool.push(Node { key: key, forward: [] });
    let idx: i64 = pool.len - 1;
    for i in lev {
        pool[idx].forward.push(-1);
    }
    for lvl in lev {
        pool[idx].forward[lvl] = pool[update[lvl]].forward[lvl];
        pool[update[lvl]].forward[lvl] = idx;
    }
    size += 1;
}

fn remove(key: i64) {
    descent(key);
    let found = pool[update[0]].forward[0];
    if found != -1 {
        if pool[found].key == key {
            let lev = level_of(key);
            for lvl in lev {
                pool[update[lvl]].forward[lvl] = pool[found].forward[lvl];
            }
            size -= 1;
        }
    }
}

fn search(key: i64) {
    var cur = head;
    var steps: i64 = 0;
    var lvl: i64 = 11;
    while lvl >= 0 {
        while true {
            let nxt = pool[cur].forward[lvl];
            if nxt == -1 { break; }
            if pool[nxt].key > key { break; }
            cur = nxt;
            steps += 1;
        }
        lvl -= 1;
    }
    total = (total * 31 + steps) % 65521;
    if pool[cur].key == key {
        total = (total * 31 + 1) % 65521;
    }
}

fn main() {
    pool.push(Node { key: -1, forward: [] });
    head = pool.len - 1;
    for i in 12 {
        pool[head].forward.push(-1);
    }
    for key in 100000 {
        insert(key);
    }
    for key in 100000 {
        search(key);
    }
    var key: i64 = 0;
    while key < 100000 {
        remove(key);
        key += 2;
    }
    for key in 100000 {
        search(key);
    }
    print(size);
    print(total);
}
