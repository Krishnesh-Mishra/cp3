// ast-interp (js entry) -- build a generated arithmetic AST of depth 10 in
// preorder from a xorshift64 stream, count its nodes, then evaluate it
// 2000 times and fold each result into a running total.
//
// Node kinds: 0 = const (value holds the constant, no children),
// 1 = neg (only left), 2 = add, 3 = mul, 4 = sub (left and right).
// Children are constructor-injected; eval normalizes every result with
// foldEval so the values stay in i64 (see README). The RNG state is a
// BigInt because it is a full u64; kinds, values and totals are Numbers.
//
// Expected output: 742 then 35079.

const DEPTH = 10;
const REPEATS = 2000;
const MOD = 65521;
const SEED = 99991n;
const MASK = 0xFFFFFFFFFFFFFFFFn;

let rngState = SEED;
let createdNodes = 0;

class Node {
    constructor(kind, value, left, right) {
        this.kind = kind;
        this.value = value;
        this.left = left;
        this.right = right;
    }
}

function foldEval(v) {
    return ((v % MOD) + MOD) % MOD;
}

function xsNext(x) {
    x ^= (x << 13n) & MASK;
    x ^= x >> 7n;
    x ^= (x << 17n) & MASK;
    return x & MASK;
}

function build(depth) {
    rngState = xsNext(rngState);
    const r = rngState;
    createdNodes += 1;
    if (depth === 0) {
        return new Node(0, Number(r % 100n) - 50, null, null);
    }
    const kind = Number(r % 4n) + 1;
    if (kind === 1) {
        const left = build(depth - 1);
        return new Node(kind, 0, left, null);
    }
    const left = build(depth - 1);
    const right = build(depth - 1);
    return new Node(kind, 0, left, right);
}

function countNodes(node) {
    if (node === null) return 0;
    return 1 + countNodes(node.left) + countNodes(node.right);
}

function evalNode(node) {
    if (node === null) return 0;
    if (node.kind === 0) return foldEval(node.value);
    if (node.kind === 1) return foldEval(-evalNode(node.left));
    if (node.kind === 2) return foldEval(evalNode(node.left) + evalNode(node.right));
    if (node.kind === 3) return foldEval(evalNode(node.left) * evalNode(node.right));
    return foldEval(evalNode(node.left) - evalNode(node.right));
}

const root = build(DEPTH);
const nodeCount = countNodes(root);
let total = 0;
for (let pass = 0; pass < REPEATS; ++pass) {
    total = (total * 31 + foldEval(evalNode(root))) % MOD;
}
console.log(nodeCount);
console.log(total);
