const N = 100_000;
const MOD = 65521;

let g_size = 0;
let g_steps = 0;

class Node {
    constructor(key, height, left, right) {
        this.key = key;
        this.height = height;
        this.left = left;
        this.right = right;
    }
}

function height(node) {
    if (node === null) return 0;
    return node.height;
}

function balance(node) {
    if (node === null) return 0;
    return height(node.left) - height(node.right);
}

function updateHeight(node) {
    const lh = height(node.left);
    const rh = height(node.right);
    node.height = 1 + (lh > rh ? lh : rh);
}

function rotateRight(y) {
    const x = y.left;
    const t = x.right;
    x.right = y;
    y.left = t;
    updateHeight(y);
    updateHeight(x);
    return x;
}

function rotateLeft(x) {
    const y = x.right;
    const t = y.left;
    y.left = x;
    x.right = t;
    updateHeight(x);
    updateHeight(y);
    return y;
}

function insertKey(root, key) {
    if (root === null) {
        g_size += 1;
        return new Node(key, 1, null, null);
    }
    if (key < root.key) {
        root.left = insertKey(root.left, key);
    } else if (key > root.key) {
        root.right = insertKey(root.right, key);
    } else {
        return root;
    }
    updateHeight(root);
    const bal = balance(root);
    if (bal > 1 && root.left !== null) {
        if (key < root.left.key) return rotateRight(root);
        if (key > root.left.key) {
            root.left = rotateLeft(root.left);
            return rotateRight(root);
        }
    }
    if (bal < -1 && root.right !== null) {
        if (key > root.right.key) return rotateLeft(root);
        if (key < root.right.key) {
            root.right = rotateRight(root.right);
            return rotateLeft(root);
        }
    }
    return root;
}

function minKey(node) {
    let cur = node;
    while (cur.left !== null) {
        cur = cur.left;
    }
    return cur.key;
}

function deleteKey(root, key) {
    if (root === null) return null;
    if (key < root.key) {
        root.left = deleteKey(root.left, key);
    } else if (key > root.key) {
        root.right = deleteKey(root.right, key);
    } else {
        if (root.left === null) {
            g_size -= 1;
            return root.right;
        }
        if (root.right === null) {
            g_size -= 1;
            return root.left;
        }
        root.key = minKey(root.right);
        root.right = deleteKey(root.right, root.key);
    }
    updateHeight(root);
    const bal = balance(root);
    if (bal > 1) {
        if (balance(root.left) < 0) {
            root.left = rotateLeft(root.left);
        }
        return rotateRight(root);
    }
    if (bal < -1) {
        if (balance(root.right) > 0) {
            root.right = rotateRight(root.right);
        }
        return rotateLeft(root);
    }
    return root;
}

function searchKey(root, key) {
    if (root === null) return false;
    g_steps += 1;
    if (key === root.key) return true;
    if (key < root.key) return searchKey(root.left, key);
    return searchKey(root.right, key);
}

let root = null;
let total = 0;
for (let k = 0; k < N; ++k) {
    root = insertKey(root, k);
}
total = (total * 31 + height(root)) % MOD;
for (let k = 0; k < N; ++k) {
    g_steps = 0;
    const found = searchKey(root, k);
    total = (total * 31 + g_steps) % MOD;
    if (found) total = (total * 31 + k) % MOD;
}
for (let k = 0; k < N; k += 2) {
    root = deleteKey(root, k);
}
total = (total * 31 + height(root)) % MOD;
for (let k = 0; k < N; ++k) {
    g_steps = 0;
    const found = searchKey(root, k);
    total = (total * 31 + g_steps) % MOD;
    if (found) total = (total * 31 + k) % MOD;
}
console.log(g_size);
console.log(total);
