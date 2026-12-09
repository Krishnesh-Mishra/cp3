// ast-interp (rust entry) -- build a generated arithmetic AST of depth 10 in
// preorder from a xorshift64 stream, count its nodes, then evaluate it
// 2000 times and fold each result into a running total.
//
// Node kinds: 0 = const (value holds the constant, no children),
// 1 = neg (only left), 2 = add, 3 = mul, 4 = sub (left and right).
// Children are constructor-injected; eval normalizes every result with
// fold_eval so the values stay in i64 (see README).
//
// Expected output: 742 then 35079.

const DEPTH: i64 = 10;
const REPEATS: i64 = 2000;
const MOD: i64 = 65521;
const SEED: u64 = 99991;

static mut RNG_STATE: u64 = SEED;
static mut CREATED_NODES: i64 = 0;

struct Node {
    kind: i64,
    value: i64,
    left: Option<Box<Node>>,
    right: Option<Box<Node>>,
}

fn fold_eval(v: i64) -> i64 {
    ((v % MOD) + MOD) % MOD
}

fn xs_next(x: u64) -> u64 {
    let mut y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    y
}

fn build(depth: i64) -> Option<Box<Node>> {
    let r = unsafe {
        RNG_STATE = xs_next(RNG_STATE);
        RNG_STATE
    };
    unsafe { CREATED_NODES += 1; }
    if depth == 0 {
        let value: i64 = (r % 100) as i64 - 50;
        return Some(Box::new(Node {
            kind: 0,
            value,
            left: None,
            right: None,
        }));
    }
    let kind: i64 = (r % 4) as i64 + 1;
    if kind == 1 {
        let left = build(depth - 1);
        return Some(Box::new(Node {
            kind,
            value: 0,
            left,
            right: None,
        }));
    }
    let left = build(depth - 1);
    let right = build(depth - 1);
    Some(Box::new(Node {
        kind,
        value: 0,
        left,
        right,
    }))
}

fn count_nodes(node: &Option<Box<Node>>) -> i64 {
    match node {
        None => 0,
        Some(n) => 1 + count_nodes(&n.left) + count_nodes(&n.right),
    }
}

fn eval_node(node: &Option<Box<Node>>) -> i64 {
    match node {
        None => 0,
        Some(n) => {
            if n.kind == 0 {
                fold_eval(n.value)
            } else if n.kind == 1 {
                fold_eval(-eval_node(&n.left))
            } else if n.kind == 2 {
                fold_eval(eval_node(&n.left) + eval_node(&n.right))
            } else if n.kind == 3 {
                fold_eval(eval_node(&n.left) * eval_node(&n.right))
            } else {
                fold_eval(eval_node(&n.left) - eval_node(&n.right))
            }
        }
    }
}

fn main() {
    let root = build(DEPTH);
    let node_count = count_nodes(&root);
    let mut total: i64 = 0;
    for _pass in 0..REPEATS {
        total = (total * 31 + fold_eval(eval_node(&root))) % MOD;
    }
    println!("{node_count}\n{total}");
}
