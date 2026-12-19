import std;

struct Node {
    value: i32,
    next: i64,
}

var pool: Node[>..] = [];

fn build() -> i64 {
    var head: i64 = -1;
    var tail: i64 = -1;
    for i in 500000 {
        let value: i32 = (((i * 31 + 7) % 10007) + 1) as i32;
        pool.push(Node { value: value, next: -1 });
        let idx: i64 = pool.len - 1;
        if tail == -1 {
            head = idx;
        } else {
            pool[tail].next = idx;
        }
        tail = idx;
    }
    return head;
}

fn fold(head: i64) -> i32 {
    var hash: i32 = 0;
    var cur = head;
    while cur != -1 {
        hash = (hash * 31 + pool[cur].value) % 65521;
        cur = pool[cur].next;
    }
    return hash;
}

fn reverse(head: i64) -> i64 {
    var prev: i64 = -1;
    var cur = head;
    while cur != -1 {
        let next = pool[cur].next;
        pool[cur].next = prev;
        prev = cur;
        cur = next;
    }
    return prev;
}

fn main() {
    var head = build();
    var total: i32 = 0;
    for pass in 4 {
        total = (total * 31 + fold(head)) % 65521;
        head = reverse(head);
        total = (total * 31 + fold(head)) % 65521;
    }
    print(500000);
    print(total);
}
