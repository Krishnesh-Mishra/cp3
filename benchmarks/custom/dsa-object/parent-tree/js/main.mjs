const DEPTH = 14;
const PASSES = 4;
const MOD = 65521;

class Node {
    constructor(value, parent) {
        this.value = value;
        this.parent = parent === null ? null : new WeakRef(parent);
        this.left = null;
        this.right = null;
    }
}

function build(depth, parent, idx) {
    const node = new Node(((idx * 31 + 7) % 10007) + 1, parent);
    if (depth > 0) {
        node.left = build(depth - 1, node, idx * 2);
        node.right = build(depth - 1, node, idx * 2 + 1);
    }
    return node;
}

function visit(node, total) {
    total = (total * 31 + node.value) % MOD;
    let ref = node.parent;
    while (ref !== null) {
        const p = ref.deref();
        if (p === undefined || p === null) break;
        total = (total * 31 + p.value) % MOD;
        ref = p.parent;
    }
    if (node.left !== null) total = visit(node.left, total);
    if (node.right !== null) total = visit(node.right, total);
    return total;
}

const root = build(DEPTH, null, 1);
let total = 0;
for (let pass = 0; pass < PASSES; ++pass) {
    total = visit(root, total);
}
console.log(32767);
console.log(total);
