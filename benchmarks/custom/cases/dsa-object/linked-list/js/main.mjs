const NODES = 500_000;
const PASSES = 4;
const MOD = 65521;

class Node {
    constructor(value) {
        this.value = value;
        this.next = null;
    }
}

function build() {
    let head = null;
    let tail = null;
    for (let i = 0; i < NODES; ++i) {
        const node = new Node(((i * 31 + 7) % 10007) + 1);
        if (tail === null) {
            head = node;
        } else {
            tail.next = node;
        }
        tail = node;
    }
    return head;
}

function fold(head) {
    let hash = 0;
    let cur = head;
    while (cur !== null) {
        hash = (hash * 31 + cur.value) % MOD;
        cur = cur.next;
    }
    return hash;
}

function reverse(head) {
    let prev = null;
    let cur = head;
    while (cur !== null) {
        const next = cur.next;
        cur.next = prev;
        prev = cur;
        cur = next;
    }
    return prev;
}

let head = build();
let total = 0;
for (let pass = 0; pass < PASSES; ++pass) {
    total = (total * 31 + fold(head)) % MOD;
    head = reverse(head);
    total = (total * 31 + fold(head)) % MOD;
}
console.log(NODES);
console.log(total);
