import std;

let RINGS: i64 = 250;
let NODES: i64 = 2000;
let STEPS: i64 = 6007;
let MOD: i64 = 65521;

struct Node {
    id: i64,
    val: i64,
    next: i64,
}

var pool: Node[>..] = [];

fn build(ring: i64) -> i64 {
    let firstId: i64 = ring * NODES;
    pool.push(Node { id: firstId, val: firstId % 97, next: -1 });
    let head: i64 = pool.len - 1;
    var tail: i64 = head;
    var pos: i64 = 1;
    while pos < NODES {
        let id: i64 = ring * NODES + pos;
        pool.push(Node { id: id, val: id % 97, next: -1 });
        let idx: i64 = pool.len - 1;
        pool[tail].next = idx;
        tail = idx;
        pos = pos + 1;
    }
    pool[tail].next = head;
    return head;
}

fn walk(head: i64, totalIn: i64) -> i64 {
    var total: i64 = totalIn;
    var cur: i64 = head;
    var step: i64 = 0;
    while step < STEPS {
        total = (total + pool[cur].val) % MOD;
        cur = pool[cur].next;
        step = step + 1;
    }
    return total;
}

fn main() {
    var total: i64 = 0;
    var steps: i64 = 0;
    var slot: i64 = -1;
    for ring in RINGS {
        slot = build(ring);
        total = walk(slot, total);
        steps = steps + STEPS;
        slot = -1;
        while pool.len > 0 {
            pool.pop();
        }
    }
    print(total);
    print(steps);
}
