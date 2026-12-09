use std::sync::atomic::{AtomicI64, Ordering};

const N: i64 = 100_000;
const MOD: i64 = 65521;

static G_SIZE: AtomicI64 = AtomicI64::new(0);
static G_STEPS: AtomicI64 = AtomicI64::new(0);

struct Node {
    key: i64,
    height: i64,
    left: Option<Box<Node>>,
    right: Option<Box<Node>>,
}

fn height(node: &Option<Box<Node>>) -> i64 {
    match node {
        None => 0,
        Some(n) => n.height,
    }
}

fn balance(node: &Option<Box<Node>>) -> i64 {
    match node {
        None => 0,
        Some(n) => height(&n.left) - height(&n.right),
    }
}

fn update_height(node: &mut Node) {
    let lh = height(&node.left);
    let rh = height(&node.right);
    node.height = 1 + if lh > rh { lh } else { rh };
}

fn rotate_right(y_opt: Option<Box<Node>>) -> Option<Box<Node>> {
    let mut y = y_opt.unwrap();
    let mut x = y.left.take().unwrap();
    let t = x.right.take();
    y.left = t;
    update_height(&mut y);
    x.right = Some(y);
    update_height(&mut x);
    Some(x)
}

fn rotate_left(x_opt: Option<Box<Node>>) -> Option<Box<Node>> {
    let mut x = x_opt.unwrap();
    let mut y = x.right.take().unwrap();
    let t = y.left.take();
    x.right = t;
    update_height(&mut x);
    y.left = Some(x);
    update_height(&mut y);
    Some(y)
}

fn insert_key(root: Option<Box<Node>>, key: i64) -> Option<Box<Node>> {
    let mut node = match root {
        None => {
            G_SIZE.fetch_add(1, Ordering::Relaxed);
            return Some(Box::new(Node {
                key,
                height: 1,
                left: None,
                right: None,
            }));
        }
        Some(n) => n,
    };
    if key < node.key {
        node.left = insert_key(node.left.take(), key);
    } else if key > node.key {
        node.right = insert_key(node.right.take(), key);
    } else {
        return Some(node);
    }
    update_height(&mut node);
    let bal: i64 = height(&node.left) - height(&node.right);
    if bal > 1 && node.left.is_some() {
        let left_key = node.left.as_ref().unwrap().key;
        if key < left_key {
            return rotate_right(Some(node));
        }
        if key > left_key {
            let left = node.left.take();
            node.left = rotate_left(left);
            return rotate_right(Some(node));
        }
    }
    if bal < -1 && node.right.is_some() {
        let right_key = node.right.as_ref().unwrap().key;
        if key > right_key {
            return rotate_left(Some(node));
        }
        if key < right_key {
            let right = node.right.take();
            node.right = rotate_right(right);
            return rotate_left(Some(node));
        }
    }
    Some(node)
}

fn min_key(node: &Node) -> i64 {
    let mut cur = node;
    while let Some(left) = cur.left.as_deref() {
        cur = left;
    }
    cur.key
}

fn delete_key(root: Option<Box<Node>>, key: i64) -> Option<Box<Node>> {
    let mut node = match root {
        None => return None,
        Some(n) => n,
    };
    if key < node.key {
        node.left = delete_key(node.left.take(), key);
    } else if key > node.key {
        node.right = delete_key(node.right.take(), key);
    } else {
        if node.left.is_none() {
            G_SIZE.fetch_sub(1, Ordering::Relaxed);
            return node.right.take();
        }
        if node.right.is_none() {
            G_SIZE.fetch_sub(1, Ordering::Relaxed);
            return node.left.take();
        }
        let succ_key = min_key(node.right.as_ref().unwrap());
        node.key = succ_key;
        node.right = delete_key(node.right.take(), succ_key);
    }
    update_height(&mut node);
    let bal: i64 = height(&node.left) - height(&node.right);
    if bal > 1 {
        if balance(&node.left) < 0 {
            let left = node.left.take();
            node.left = rotate_left(left);
        }
        return rotate_right(Some(node));
    }
    if bal < -1 {
        if balance(&node.right) > 0 {
            let right = node.right.take();
            node.right = rotate_right(right);
        }
        return rotate_left(Some(node));
    }
    Some(node)
}

fn search_key(root: &Option<Box<Node>>, key: i64) -> bool {
    match root {
        None => false,
        Some(node) => {
            G_STEPS.fetch_add(1, Ordering::Relaxed);
            if key == node.key {
                true
            } else if key < node.key {
                search_key(&node.left, key)
            } else {
                search_key(&node.right, key)
            }
        }
    }
}

fn main() {
    let mut root: Option<Box<Node>> = None;
    let mut total: i64 = 0;
    for k in 0..N {
        root = insert_key(root, k);
    }
    total = (total * 31 + height(&root)) % MOD;
    for k in 0..N {
        G_STEPS.store(0, Ordering::Relaxed);
        let found = search_key(&root, k);
        let steps = G_STEPS.load(Ordering::Relaxed);
        total = (total * 31 + steps) % MOD;
        if found {
            total = (total * 31 + k) % MOD;
        }
    }
    for k in (0..N).step_by(2) {
        root = delete_key(root, k);
    }
    total = (total * 31 + height(&root)) % MOD;
    for k in 0..N {
        G_STEPS.store(0, Ordering::Relaxed);
        let found = search_key(&root, k);
        let steps = G_STEPS.load(Ordering::Relaxed);
        total = (total * 31 + steps) % MOD;
        if found {
            total = (total * 31 + k) % MOD;
        }
    }
    println!("{}\n{}", G_SIZE.load(Ordering::Relaxed), total);
}
