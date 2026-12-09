const ITERATIONS: i64 = 100_000;
const KEY_MOD: u64 = 1_000_000;
const MOD: i64 = 65521;

static mut SIZE: i64 = 0;

struct Node {
    key: i64,
    left: Option<Box<Node>>,
    right: Option<Box<Node>>,
}

fn xs_next(x: u64) -> u64 {
    let mut y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    y
}

fn insert(root: Option<Box<Node>>, key: i64) -> Option<Box<Node>> {
    match root {
        None => {
            unsafe { SIZE += 1; }
            Some(Box::new(Node {
                key,
                left: None,
                right: None,
            }))
        }
        Some(mut node) => {
            if key < node.key {
                node.left = insert(node.left.take(), key);
            } else if key > node.key {
                node.right = insert(node.right.take(), key);
            }
            Some(node)
        }
    }
}

// Search returns steps when found and -steps when not found (0 for an
// empty tree); steps counts the nodes visited.
fn search(root: &Option<Box<Node>>, key: i64) -> i64 {
    match root {
        None => 0,
        Some(node) => {
            if key == node.key {
                1
            } else {
                let rest = if key < node.key {
                    search(&node.left, key)
                } else {
                    search(&node.right, key)
                };
                if rest > 0 {
                    rest + 1
                } else if rest < 0 {
                    rest - 1
                } else {
                    -1
                }
            }
        }
    }
}

fn min_key(root: &Option<Box<Node>>) -> i64 {
    match root {
        Some(node) => {
            if node.left.is_none() {
                node.key
            } else {
                min_key(&node.left)
            }
        }
        None => 0,
    }
}

fn delete_node(root: Option<Box<Node>>, key: i64) -> Option<Box<Node>> {
    match root {
        None => None,
        Some(mut node) => {
            if key < node.key {
                node.left = delete_node(node.left.take(), key);
                Some(node)
            } else if key > node.key {
                node.right = delete_node(node.right.take(), key);
                Some(node)
            } else {
                let left = node.left.take();
                let right = node.right.take();
                if left.is_none() {
                    unsafe { SIZE -= 1; }
                    right
                } else if right.is_none() {
                    unsafe { SIZE -= 1; }
                    left
                } else {
                    let succ = min_key(&right);
                    node.key = succ;
                    node.left = left;
                    node.right = delete_node(right, succ);
                    Some(node)
                }
            }
        }
    }
}

fn main() {
    let mut root: Option<Box<Node>> = None;
    let mut r: u64 = 12345;
    for _i in 0..ITERATIONS {
        r = xs_next(r);
        let key = (r % KEY_MOD) as i64;
        root = insert(root, key);
    }

    let mut total: i64 = 0;
    let mut found_count2: i64 = 0;
    r = 12345;
    for _i in 0..ITERATIONS {
        r = xs_next(r);
        let key = (r % KEY_MOD) as i64;
        let result = search(&root, key);
        let steps = if result >= 0 { result } else { -result };
        total = (total * 31 + steps) % MOD;
        if result > 0 {
            total = (total * 31 + key) % MOD;
            found_count2 += 1;
        }
    }
    let _ = found_count2;

    r = 12345;
    for i in 0..ITERATIONS {
        r = xs_next(r);
        let key = (r % KEY_MOD) as i64;
        if i % 2 == 0 {
            root = delete_node(root, key);
        }
    }

    r = 12345;
    for _i in 0..ITERATIONS {
        r = xs_next(r);
        let key = (r % KEY_MOD) as i64;
        let result = search(&root, key);
        let steps = if result >= 0 { result } else { -result };
        total = (total * 31 + steps) % MOD;
        if result > 0 {
            total = (total * 31 + key) % MOD;
        }
    }

    let size = unsafe { SIZE };
    println!("{size}\n{total}");
}
