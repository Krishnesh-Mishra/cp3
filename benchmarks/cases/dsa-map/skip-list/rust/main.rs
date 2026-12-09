use std::cell::RefCell;
use std::rc::Rc;

const N: i64 = 100_000;
const MAXLVL: usize = 12;
const MOD: i64 = 65521;

struct Node {
    key: i64,
    forward: Vec<Option<Rc<RefCell<Node>>>>,
}

fn level_of(key: i64) -> usize {
    let mut z: u64 = ((key + 1) as u64 * 2654435761) % 4294967296;
    let mut level: usize = 1;
    while z >= 2147483648 && level < MAXLVL {
        level += 1;
        z = (z << 1) % 4294967296;
    }
    level
}

fn descent(head: &Rc<RefCell<Node>>, key: i64, update: &mut [Rc<RefCell<Node>>; MAXLVL]) {
    let mut cur = head.clone();
    for lvl in (0..MAXLVL).rev() {
        loop {
            let next = cur.borrow().forward[lvl].clone();
            match next {
                Some(nxt) if nxt.borrow().key < key => {
                    cur = nxt;
                }
                _ => break,
            }
        }
        update[lvl] = cur.clone();
    }
}

fn insert(head: &Rc<RefCell<Node>>, size: &mut i64, key: i64) {
    let mut update: [Rc<RefCell<Node>>; MAXLVL] = std::array::from_fn(|_| head.clone());
    descent(head, key, &mut update);
    let lev = level_of(key);
    let node = Rc::new(RefCell::new(Node {
        key,
        forward: vec![None; lev],
    }));
    for lvl in 0..lev {
        let succ = update[lvl].borrow().forward[lvl].clone();
        node.borrow_mut().forward[lvl] = succ;
        update[lvl].borrow_mut().forward[lvl] = Some(node.clone());
    }
    *size += 1;
}

fn remove(head: &Rc<RefCell<Node>>, size: &mut i64, key: i64) {
    let mut update: [Rc<RefCell<Node>>; MAXLVL] = std::array::from_fn(|_| head.clone());
    descent(head, key, &mut update);
    let found = update[0].borrow().forward[0].clone();
    if let Some(found_node) = found {
        if found_node.borrow().key == key {
            let lev = level_of(key);
            for lvl in 0..lev {
                let succ = found_node.borrow().forward[lvl].clone();
                update[lvl].borrow_mut().forward[lvl] = succ;
            }
            *size -= 1;
        }
    }
}

fn search(head: &Rc<RefCell<Node>>, total: &mut i64, key: i64) {
    let mut cur = head.clone();
    let mut steps: i64 = 0;
    for lvl in (0..MAXLVL).rev() {
        loop {
            let next = cur.borrow().forward[lvl].clone();
            match next {
                Some(nxt) if nxt.borrow().key <= key => {
                    cur = nxt;
                    steps += 1;
                }
                _ => break,
            }
        }
    }
    *total = (*total * 31 + steps) % MOD;
    if cur.borrow().key == key {
        *total = (*total * 31 + 1) % MOD;
    }
}

fn main() {
    let head = Rc::new(RefCell::new(Node {
        key: -1,
        forward: vec![None; MAXLVL],
    }));
    let mut size: i64 = 0;
    let mut total: i64 = 0;
    for key in 0..N {
        insert(&head, &mut size, key);
    }
    for key in 0..N {
        search(&head, &mut total, key);
    }
    let mut key: i64 = 0;
    while key < N {
        remove(&head, &mut size, key);
        key += 2;
    }
    for key in 0..N {
        search(&head, &mut total, key);
    }
    println!("{size}\n{total}");
    // Leak the list instead of dropping it: dropping the head Rc would
    // recurse down the level-0 chain and overflow the stack.
    std::mem::forget(head);
}
