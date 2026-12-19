const RINGS = 250;
const NODES = 2000;
const STEPS = 3 * NODES + 7;
const MOD = 65521;

class Node {
    constructor(id, val) {
        this.id = id;
        this.val = val;
        this.next = null;
    }
}

function build(ring) {
    const firstId = ring * NODES;
    const head = new Node(firstId, firstId % 97);
    let tail = head;
    for (let pos = 1; pos < NODES; ++pos) {
        const id = ring * NODES + pos;
        const node = new Node(id, id % 97);
        tail.next = node;
        tail = node;
    }
    tail.next = head;
    return head;
}

function walk(head, total) {
    let cur = head;
    for (let step = 0; step < STEPS; ++step) {
        total = (total + cur.val) % MOD;
        cur = cur.next;
    }
    return total;
}

function sleep0() {
    return new Promise((resolve) => setTimeout(resolve, 0));
}

let slot = null;
let total = 0;
let steps = 0;
for (let ring = 0; ring < RINGS; ++ring) {
    slot = build(ring);
    total = walk(slot, total);
    steps += STEPS;
    slot = null;
    await sleep0();
    await sleep0();
    await sleep0();
}
console.log(total);
console.log(steps);
