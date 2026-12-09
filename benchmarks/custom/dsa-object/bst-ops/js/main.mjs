const ITERATIONS = 100_000;
const KEY_MOD = 1_000_000;
const MOD = 65521;
const MASK = 0xFFFFFFFFFFFFFFFFn;

let size = 0;

class Node {
    constructor(key, left, right) {
        this.key = key;
        this.left = left;
        this.right = right;
    }
}

function xs_next(x) {
    let y = x;
    y ^= (y << 13n) & MASK;
    y ^= y >> 7n;
    y ^= (y << 17n) & MASK;
    return y & MASK;
}

function insert(root, key) {
    if (root === null) {
        size += 1;
        return new Node(key, null, null);
    }
    if (key < root.key) {
        root.left = insert(root.left, key);
    } else if (key > root.key) {
        root.right = insert(root.right, key);
    }
    return root;
}

// Search returns steps when found and -steps when not found (0 for an
// empty tree); steps counts the nodes visited.
function search(root, key) {
    if (root === null) return 0;
    if (key === root.key) return 1;
    let rest;
    if (key < root.key) {
        rest = search(root.left, key);
    } else {
        rest = search(root.right, key);
    }
    if (rest > 0) return rest + 1;
    if (rest < 0) return rest - 1;
    return -1;
}

function minKey(root) {
    if (root.left === null) return root.key;
    return minKey(root.left);
}

function deleteNode(root, key) {
    if (root === null) return null;
    if (key < root.key) {
        root.left = deleteNode(root.left, key);
        return root;
    }
    if (key > root.key) {
        root.right = deleteNode(root.right, key);
        return root;
    }
    if (root.left === null) {
        size -= 1;
        return root.right;
    }
    if (root.right === null) {
        size -= 1;
        return root.left;
    }
    const succ = minKey(root.right);
    root.key = succ;
    root.right = deleteNode(root.right, succ);
    return root;
}

let root = null;
let r = 12345n;
for (let i = 0; i < ITERATIONS; ++i) {
    r = xs_next(r);
    const key = Number(r % BigInt(KEY_MOD));
    root = insert(root, key);
}

let total = 0;
let foundCount2 = 0;
r = 12345n;
for (let i = 0; i < ITERATIONS; ++i) {
    r = xs_next(r);
    const key = Number(r % BigInt(KEY_MOD));
    const result = search(root, key);
    const steps = result >= 0 ? result : -result;
    total = (total * 31 + steps) % MOD;
    if (result > 0) {
        total = (total * 31 + key) % MOD;
        foundCount2 += 1;
    }
}

r = 12345n;
for (let i = 0; i < ITERATIONS; ++i) {
    r = xs_next(r);
    const key = Number(r % BigInt(KEY_MOD));
    if (i % 2 === 0) {
        root = deleteNode(root, key);
    }
}

r = 12345n;
for (let i = 0; i < ITERATIONS; ++i) {
    r = xs_next(r);
    const key = Number(r % BigInt(KEY_MOD));
    const result = search(root, key);
    const steps = result >= 0 ? result : -result;
    total = (total * 31 + steps) % MOD;
    if (result > 0) {
        total = (total * 31 + key) % MOD;
    }
}

console.log(size);
console.log(total);
