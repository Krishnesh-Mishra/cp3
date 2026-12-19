import std;

struct Node {
    key: i64,
    height: i64,
    left: i64,
    right: i64,
}

var pool: Node[>..] = [];
var g_size: i64 = 0;
var g_steps: i64 = 0;

fn height(idx: i64) -> i64 {
    if idx == -1 { return 0; }
    return pool[idx].height;
}

fn balance(idx: i64) -> i64 {
    if idx == -1 { return 0; }
    return height(pool[idx].left) - height(pool[idx].right);
}

fn updateHeight(idx: i64) {
    let lh = height(pool[idx].left);
    let rh = height(pool[idx].right);
    if lh > rh {
        pool[idx].height = 1 + lh;
    } else {
        pool[idx].height = 1 + rh;
    }
}

fn rotateRight(y: i64) -> i64 {
    let x = pool[y].left;
    let t = pool[x].right;
    pool[x].right = y;
    pool[y].left = t;
    updateHeight(y);
    updateHeight(x);
    return x;
}

fn rotateLeft(x: i64) -> i64 {
    let y = pool[x].right;
    let t = pool[y].left;
    pool[y].left = x;
    pool[x].right = t;
    updateHeight(x);
    updateHeight(y);
    return y;
}

recursive fn insertKey(root: i64, key: i64) -> i64 {
    if root == -1 {
        g_size = g_size + 1;
        pool.push(Node { key: key, height: 1, left: -1, right: -1 });
        return pool.len - 1;
    }
    if key < pool[root].key {
        let newLeft = insertKey(pool[root].left, key);
        pool[root].left = newLeft;
    } else if key > pool[root].key {
        let newRight = insertKey(pool[root].right, key);
        pool[root].right = newRight;
    } else {
        return root;
    }
    updateHeight(root);
    let bal = balance(root);
    if bal > 1 {
        let leftIdx = pool[root].left;
        if leftIdx != -1 {
            if key < pool[leftIdx].key { return rotateRight(root); }
            if key > pool[leftIdx].key {
                pool[root].left = rotateLeft(leftIdx);
                return rotateRight(root);
            }
        }
    }
    if bal < -1 {
        let rightIdx = pool[root].right;
        if rightIdx != -1 {
            if key > pool[rightIdx].key { return rotateLeft(root); }
            if key < pool[rightIdx].key {
                pool[root].right = rotateRight(rightIdx);
                return rotateLeft(root);
            }
        }
    }
    return root;
}

fn minKey(root: i64) -> i64 {
    var cur = root;
    while pool[cur].left != -1 {
        cur = pool[cur].left;
    }
    return pool[cur].key;
}

recursive fn deleteKey(root: i64, key: i64) -> i64 {
    if root == -1 { return -1; }
    if key < pool[root].key {
        let newLeft = deleteKey(pool[root].left, key);
        pool[root].left = newLeft;
    } else if key > pool[root].key {
        let newRight = deleteKey(pool[root].right, key);
        pool[root].right = newRight;
    } else {
        let leftIdx = pool[root].left;
        let rightIdx = pool[root].right;
        if leftIdx == -1 {
            g_size = g_size - 1;
            return rightIdx;
        }
        if rightIdx == -1 {
            g_size = g_size - 1;
            return leftIdx;
        }
        pool[root].key = minKey(rightIdx);
        let newRight = deleteKey(rightIdx, pool[root].key);
        pool[root].right = newRight;
    }
    updateHeight(root);
    let bal = balance(root);
    if bal > 1 {
        let lc = pool[root].left;
        if lc != -1 {
            if balance(lc) < 0 {
                pool[root].left = rotateLeft(lc);
            }
        }
        return rotateRight(root);
    }
    if bal < -1 {
        let rc = pool[root].right;
        if rc != -1 {
            if balance(rc) > 0 {
                pool[root].right = rotateRight(rc);
            }
        }
        return rotateLeft(root);
    }
    return root;
}

recursive fn searchKey(root: i64, key: i64) -> bool {
    if root == -1 { return false; }
    g_steps = g_steps + 1;
    if key == pool[root].key { return true; }
    if key < pool[root].key { return searchKey(pool[root].left, key); }
    return searchKey(pool[root].right, key);
}

fn main() {
    var root: i64 = -1;
    var total: i64 = 0;
    for k in 100000 {
        root = insertKey(root, k);
    }
    total = (total * 31 + height(root)) % 65521;
    for k in 100000 {
        g_steps = 0;
        let found = searchKey(root, k);
        total = (total * 31 + g_steps) % 65521;
        if found { total = (total * 31 + k) % 65521; }
    }
    var dk: i64 = 0;
    while dk < 100000 {
        root = deleteKey(root, dk);
        dk = dk + 2;
    }
    total = (total * 31 + height(root)) % 65521;
    for k in 100000 {
        g_steps = 0;
        let found = searchKey(root, k);
        total = (total * 31 + g_steps) % 65521;
        if found { total = (total * 31 + k) % 65521; }
    }
    print(g_size);
    print(total);
}
