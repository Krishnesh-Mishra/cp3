// ast-interp (goose entry) -- build a generated arithmetic AST of depth 10 in
// preorder from a xorshift64 stream, count its nodes, then evaluate it
// 2000 times and fold each result into a running total.
//
// Node kinds: 0 = const (value holds the constant, no children),
// 1 = neg (only left), 2 = add, 3 = mul, 4 = sub (left and right).
// Goose has no reference type, so nodes live in a pool array linked by
// i64 index (-1 is null); the draw order is still preorder and children
// are stored in the node when it is pushed. Eval normalizes every result
// with fold_eval so the values stay in i64 (see README).
//
// Expected output: 742 then 35079.
import std;

let DEPTH = 10;
let REPEATS = 2000;
let MOD = 65521;

struct Node {
    kind: i64,
    value: i64,
    left: i64,
    right: i64,
}

var pool: Node[>..] = [];
var rng_state: u64 = 99991;
var created_nodes: i64 = 0;

fn fold_eval(v: i64) -> i64 {
    return ((v % MOD) + MOD) % MOD;
}

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

recursive fn build(depth: i64) -> i64 {
    rng_state = xs_next(rng_state);
    let r = rng_state;
    created_nodes = created_nodes + 1;
    if depth == 0 {
        pool.push(Node { kind: 0, value: ((r % 100) as i64) - 50, left: -1, right: -1 });
        return pool.len - 1;
    }
    let kind: i64 = ((r % 4) as i64) + 1;
    if kind == 1 {
        let left = build(depth - 1);
        pool.push(Node { kind: kind, value: 0, left: left, right: -1 });
        return pool.len - 1;
    }
    let left = build(depth - 1);
    let right = build(depth - 1);
    pool.push(Node { kind: kind, value: 0, left: left, right: right });
    return pool.len - 1;
}

recursive fn count_nodes(idx: i64) -> i64 {
    if idx == -1 { return 0; }
    return 1 + count_nodes(pool[idx].left) + count_nodes(pool[idx].right);
}

recursive fn eval_node(idx: i64) -> i64 {
    if idx == -1 { return 0; }
    let kind = pool[idx].kind;
    if kind == 0 { return fold_eval(pool[idx].value); }
    if kind == 1 { return fold_eval(-eval_node(pool[idx].left)); }
    if kind == 2 { return fold_eval(eval_node(pool[idx].left) + eval_node(pool[idx].right)); }
    if kind == 3 { return fold_eval(eval_node(pool[idx].left) * eval_node(pool[idx].right)); }
    return fold_eval(eval_node(pool[idx].left) - eval_node(pool[idx].right));
}

fn main() {
    let root = build(DEPTH);
    let node_count = count_nodes(root);
    var total: i64 = 0;
    for pass in REPEATS {
        total = (total * 31 + fold_eval(eval_node(root))) % MOD;
    }
    print(node_count);
    print(total);
}
