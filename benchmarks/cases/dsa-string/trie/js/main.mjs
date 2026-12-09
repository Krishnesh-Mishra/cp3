const WORDS = 50000;
const LEN = 8;
const MOD = 65521;
const MASK = (1n << 64n) - 1n;

class Node {
    constructor(ch, child, sibling, terminal) {
        this.ch = ch;
        this.child = child;
        this.sibling = sibling;
        this.terminal = terminal;
    }
}

function xsNext(x) {
    let y = x;
    y = y ^ ((y << 13n) & MASK);
    y = y ^ (y >> 7n);
    y = y ^ ((y << 17n) & MASK);
    return y & MASK;
}

function findChild(start, code) {
    let cur = start;
    while (cur !== null) {
        if (cur.ch === code) return cur;
        cur = cur.sibling;
    }
    return null;
}

function appendChild(parent, node) {
    if (parent.child === null) {
        parent.child = node;
        return;
    }
    let cur = parent.child;
    while (cur.sibling !== null) {
        cur = cur.sibling;
    }
    cur.sibling = node;
}

const root = new Node(-1, null, null, false);
let nodeCount = 0;

let r = 12345n;
for (let w = 0; w < WORDS; ++w) {
    let cur = root;
    let finalNode = root;
    for (let p = 0; p < LEN; ++p) {
        r = xsNext(r);
        const code = Number(r % 26n);
        const found = findChild(cur.child, code);
        if (found !== null) {
            cur = found;
        } else {
            const node = new Node(code, null, null, false);
            ++nodeCount;
            appendChild(cur, node);
            cur = node;
        }
        finalNode = cur;
    }
    finalNode.terminal = true;
}

let total = 0;

r = 12345n;
for (let w = 0; w < WORDS; ++w) {
    let cur = root;
    let alive = true;
    let lastCode = 0;
    for (let p = 0; p < LEN; ++p) {
        r = xsNext(r);
        const code = Number(r % 26n);
        lastCode = code;
        if (alive) {
            const found = findChild(cur.child, code);
            if (found !== null) {
                cur = found;
            } else {
                alive = false;
            }
        }
    }
    const foundWord = alive && cur.terminal;
    total = (total * 31 + (foundWord ? 1 : 0)) % MOD;
    total = (total * 31 + lastCode) % MOD;
}

r = 12345n;
for (let w = 0; w < WORDS; ++w) {
    let cur = root;
    let alive = true;
    let lastCode = 0;
    for (let p = 0; p < LEN; ++p) {
        r = xsNext(r);
        let code = Number(r % 26n);
        if (p === LEN - 1) code = (code + 1) % 26;
        lastCode = code;
        if (alive) {
            const found = findChild(cur.child, code);
            if (found !== null) {
                cur = found;
            } else {
                alive = false;
            }
        }
    }
    const foundWord = alive && cur.terminal;
    total = (total * 31 + (foundWord ? 1 : 0)) % MOD;
    total = (total * 31 + lastCode) % MOD;
}

console.log(nodeCount);
console.log(total);
