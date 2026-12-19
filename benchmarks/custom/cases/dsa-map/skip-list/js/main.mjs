const N = 100000;
const MAXLVL = 12;
const MOD = 65521;

class Node {
    constructor(key, level) {
        this.key = key;
        this.forward = new Array(level).fill(null);
    }
}

let head = new Node(-1, MAXLVL);
let size = 0;
let total = 0;

function levelOf(key) {
    let z = ((key + 1) * 2654435761) % 4294967296;
    let level = 1;
    while (z >= 2147483648 && level < MAXLVL) {
        level += 1;
        z = (z * 2) % 4294967296;
    }
    return level;
}

function descent(key, update) {
    let cur = head;
    for (let lvl = MAXLVL - 1; lvl >= 0; --lvl) {
        while (cur.forward[lvl] !== null && cur.forward[lvl].key < key) {
            cur = cur.forward[lvl];
        }
        update[lvl] = cur;
    }
}

function insert(key) {
    const update = new Array(MAXLVL);
    descent(key, update);
    const lev = levelOf(key);
    const node = new Node(key, lev);
    for (let lvl = 0; lvl < lev; ++lvl) {
        node.forward[lvl] = update[lvl].forward[lvl];
        update[lvl].forward[lvl] = node;
    }
    size += 1;
}

function remove(key) {
    const update = new Array(MAXLVL);
    descent(key, update);
    const found = update[0].forward[0];
    if (found !== null && found.key === key) {
        const lev = levelOf(key);
        for (let lvl = 0; lvl < lev; ++lvl) {
            update[lvl].forward[lvl] = found.forward[lvl];
        }
        size -= 1;
    }
}

function search(key) {
    let cur = head;
    let steps = 0;
    for (let lvl = MAXLVL - 1; lvl >= 0; --lvl) {
        while (cur.forward[lvl] !== null && cur.forward[lvl].key <= key) {
            cur = cur.forward[lvl];
            steps += 1;
        }
    }
    total = (total * 31 + steps) % MOD;
    if (cur.key === key) {
        total = (total * 31 + 1) % MOD;
    }
}

for (let key = 0; key < N; ++key) {
    insert(key);
}
for (let key = 0; key < N; ++key) {
    search(key);
}
for (let key = 0; key < N; key += 2) {
    remove(key);
}
for (let key = 0; key < N; ++key) {
    search(key);
}
console.log(size);
console.log(total);
