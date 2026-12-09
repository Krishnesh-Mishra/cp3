const N = 200000;
const OPS = 300000;
const MOD = 65521;

const MASK64 = 0xFFFFFFFFFFFFFFFFn;

function xsNext(x) {
    let y = x;
    y ^= (y << 13n) & MASK64;
    y ^= y >> 7n;
    y ^= (y << 17n) & MASK64;
    return y & MASK64;
}

class Elem {
    constructor(id) {
        this.id = id;
        this.parent = null;
        this.rank = 0;
    }
}

function find(x0) {
    let x = x0;
    while (x.parent !== x) {
        x.parent = x.parent.parent;
        x = x.parent;
    }
    return x;
}

function unite(a, b) {
    let ra = find(a);
    let rb = find(b);
    if (ra === rb) return;
    if (ra.rank < rb.rank) {
        const t = ra;
        ra = rb;
        rb = t;
    }
    rb.parent = ra;
    if (ra.rank === rb.rank) {
        ra.rank += 1;
    }
}

const elems = [];
for (let i = 0; i < N; ++i) {
    const node = new Elem(i);
    node.parent = node;
    elems.push(node);
}

let r = 12345n;
for (let op = 0; op < OPS; ++op) {
    r = xsNext(r);
    const a = Number(r % BigInt(N));
    r = xsNext(r);
    const b = Number(r % BigInt(N));
    unite(elems[a], elems[b]);
}

const seen = new Array(N).fill(false);
let components = 0;
let total = 0;
for (let i = 0; i < N; ++i) {
    const root = find(elems[i]);
    total = (total * 31 + (root.id + 1)) % MOD;
    if (!seen[root.id]) {
        seen[root.id] = true;
        components += 1;
    }
}
console.log(components);
console.log(total);
